#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHUNK_SIZE (1024U * 1024U)
#define KEYWORD_CAP 256U
#define DEFAULT_CONTEXT_LEN 16U
#define MAX_CONTEXT_LEN 4096U

typedef struct KeywordNode {
    char Word[KEYWORD_CAP];
    struct KeywordNode *Next;
} KeywordNode;

typedef struct MatchNode {
    char Keyword[KEYWORD_CAP];
    unsigned long Offset;
    unsigned char *ContextBefore;
    unsigned char *ContextAfter;
    size_t BeforeLen;
    size_t AfterLen;
    size_t ContextLen;
    struct MatchNode *Next;
} MatchNode;

static void PrintUsage(const char *ProgramName);
static int ParseSize(const char *Text, size_t *Value);
static int ParseArgs(int Argc, char **Argv, const char **ImagePath, const char **WordlistPath, size_t *ContextLen, bool *HexOutput);
static int RunInteractive(char *ImageBuf, size_t ImageCap, char *WordBuf, size_t WordCap, size_t *ContextLen, bool *HexOutput);
static FILE *OpenImage(const char *Filename, unsigned long *ImageSize);
static int CopyKeyword(char Dest[KEYWORD_CAP], const char *Src);
static KeywordNode *KeywordPush(KeywordNode *Head, const char *Word);
static KeywordNode *KeywordLoad(const char *Filename);
static void KeywordPrint(const KeywordNode *Head);
static void KeywordFree(KeywordNode *Head);
static MatchNode *MatchPush(MatchNode *Head, const char *Keyword, unsigned long Offset, const unsigned char *ContextBefore, size_t BeforeLen, const unsigned char *ContextAfter, size_t AfterLen, size_t ContextLen);
static void MatchPrintReport(const MatchNode *Head, bool HexOutput);
static void MatchFree(MatchNode *Head);
static MatchNode *ScanImage(const char *ImagePath, const KeywordNode *Keywords, size_t ContextLen);
static void PrintPrintableBytes(const unsigned char *Bytes, size_t Len);
static void PrintHexBytes(const unsigned char *Bytes, size_t Len);

int main(int Argc, char **Argv)
{
    const char *ImagePath = NULL;
    const char *WordlistPath = NULL;
    size_t ContextLen = DEFAULT_CONTEXT_LEN;
    bool HexOutput = false;
    KeywordNode *Keywords = NULL;
    MatchNode *Matches = NULL;
    int Result = EXIT_FAILURE;
    static char ImageBuf[PATH_MAX];
    static char WordBuf[PATH_MAX];

    if (Argc == 1) {
        if (RunInteractive(ImageBuf, sizeof(ImageBuf), WordBuf, sizeof(WordBuf), &ContextLen, &HexOutput) != 0) {
            goto cleanup;
        }
        ImagePath = ImageBuf;
        WordlistPath = WordBuf;
    } else if (ParseArgs(Argc, Argv, &ImagePath, &WordlistPath, &ContextLen, &HexOutput) != 0) {
        PrintUsage(Argv[0]);
        goto cleanup;
    }

    Keywords = KeywordLoad(WordlistPath);
    KeywordPrint(Keywords);

    Matches = ScanImage(ImagePath, Keywords, ContextLen);
    MatchPrintReport(Matches, HexOutput);
    Result = EXIT_SUCCESS;

cleanup:
    MatchFree(Matches);
    KeywordFree(Keywords);
    return Result;
}

static void PrintUsage(const char *ProgramName)
{
    fprintf(stderr, "Usage: %s <image> <wordlist> [--context N] [--hex]\n", ProgramName);
    fprintf(stderr, "       %s            (run with no args for interactive mode)\n", ProgramName);
}

static int ReadLineTrim(char *Buf, size_t Cap)
{
    char *Term = NULL;

    if ((Buf == NULL) || (Cap == 0U) || (Cap > (size_t)INT_MAX)) {
        return -1;
    }

    if (fgets(Buf, (int)Cap, stdin) == NULL) {
        return -1;
    }

    Term = strpbrk(Buf, "\r\n");
    if (Term != NULL) {
        *Term = '\0';
    }

    return 0;
}

static int CopyString(char *Dest, size_t Cap, const char *Src)
{
    int Written = 0;

    if ((Dest == NULL) || (Src == NULL) || (Cap == 0U)) {
        return -1;
    }

    Written = snprintf(Dest, Cap, "%s", Src);
    if ((Written < 0) || ((size_t)Written >= Cap)) {
        return -1;
    }

    return 0;
}

static int RunInteractive(char *ImageBuf, size_t ImageCap, char *WordBuf, size_t WordCap, size_t *ContextLen, bool *HexOutput)
{
    char Line[PATH_MAX];

    if ((ImageBuf == NULL) || (WordBuf == NULL) || (ContextLen == NULL) || (HexOutput == NULL)) {
        return -1;
    }

    printf("memscan \xE2\x80\x94 interactive mode\n");

    printf("Image path [usb.img]: ");
    (void)fflush(stdout);
    if (ReadLineTrim(Line, sizeof(Line)) != 0) {
        fprintf(stderr, "Failed to read image path\n");
        return -1;
    }
    if (CopyString(ImageBuf, ImageCap, (Line[0] == '\0') ? "usb.img" : Line) != 0) {
        fprintf(stderr, "Image path is too long\n");
        return -1;
    }

    printf("Wordlist path [wordlist.txt]: ");
    (void)fflush(stdout);
    if (ReadLineTrim(Line, sizeof(Line)) != 0) {
        fprintf(stderr, "Failed to read wordlist path\n");
        return -1;
    }
    if (CopyString(WordBuf, WordCap, (Line[0] == '\0') ? "wordlist.txt" : Line) != 0) {
        fprintf(stderr, "Wordlist path is too long\n");
        return -1;
    }

    printf("Context length [%u]: ", (unsigned int)*ContextLen);
    (void)fflush(stdout);
    if (ReadLineTrim(Line, sizeof(Line)) != 0) {
        fprintf(stderr, "Failed to read context length\n");
        return -1;
    }
    if (Line[0] != '\0') {
        if (ParseSize(Line, ContextLen) != 0) {
            fprintf(stderr, "Invalid context length (must be 0..%u)\n", (unsigned int)MAX_CONTEXT_LEN);
            return -1;
        }
    }

    printf("Hex output? (y/N): ");
    (void)fflush(stdout);
    if (ReadLineTrim(Line, sizeof(Line)) != 0) {
        fprintf(stderr, "Failed to read hex choice\n");
        return -1;
    }
    *HexOutput = ((Line[0] == 'y') || (Line[0] == 'Y'));

    printf("[*] Scanning '%s' with '%s' (context=%u, hex=%s)...\n",
           ImageBuf, WordBuf, (unsigned int)*ContextLen, *HexOutput ? "yes" : "no");

    return 0;
}

static int ParseSize(const char *Text, size_t *Value)
{
    char *End = NULL;
    unsigned long Parsed = 0UL;

    if ((Text == NULL) || (Value == NULL) || (Text[0] == '\0')) {
        return -1;
    }

    errno = 0;
    Parsed = strtoul(Text, &End, 10);
    if ((errno != 0) || (End == Text) || (*End != '\0') || (Parsed > MAX_CONTEXT_LEN)) {
        return -1;
    }

    *Value = (size_t)Parsed;
    return 0;
}

static int ParseArgs(int Argc, char **Argv, const char **ImagePath, const char **WordlistPath, size_t *ContextLen, bool *HexOutput)
{
    int Index = 3;

    if ((Argc < 3) || (Argv == NULL) || (ImagePath == NULL) || (WordlistPath == NULL) || (ContextLen == NULL) || (HexOutput == NULL)) {
        return -1;
    }

    *ImagePath = Argv[1];
    *WordlistPath = Argv[2];

    while (Index < Argc) {
        if (strcmp(Argv[Index], "--hex") == 0) {
            *HexOutput = true;
            Index++;
        } else if (strcmp(Argv[Index], "--context") == 0) {
            if ((Index + 1) >= Argc) {
                return -1;
            }
            if (ParseSize(Argv[Index + 1], ContextLen) != 0) {
                return -1;
            }
            Index += 2;
        } else {
            return -1;
        }
    }

    return 0;
}

static FILE *OpenImage(const char *Filename, unsigned long *ImageSize)
{
    FILE *Fp = NULL;
    long Size = 0L;

    if ((Filename == NULL) || (ImageSize == NULL)) {
        fprintf(stderr, "Invalid image argument\n");
        exit(EXIT_FAILURE);
    }

    Fp = fopen(Filename, "rb");
    if (Fp == NULL) {
        perror(Filename);
        exit(EXIT_FAILURE);
    }

    if (fseek(Fp, 0L, SEEK_END) != 0) {
        perror("fseek");
        (void)fclose(Fp);
        exit(EXIT_FAILURE);
    }

    Size = ftell(Fp);
    if (Size < 0L) {
        perror("ftell");
        (void)fclose(Fp);
        exit(EXIT_FAILURE);
    }

    rewind(Fp);
    *ImageSize = (unsigned long)Size;
    printf("[*] Image: '%s' size: %lu bytes (%lu MB)\n", Filename, *ImageSize, *ImageSize / (1024UL * 1024UL));

    return Fp;
}

static int CopyKeyword(char Dest[KEYWORD_CAP], const char *Src)
{
    int Written = 0;

    if ((Dest == NULL) || (Src == NULL)) {
        return -1;
    }

    Written = snprintf(Dest, KEYWORD_CAP, "%s", Src);
    if ((Written < 0) || ((size_t)Written >= KEYWORD_CAP)) {
        return -1;
    }

    return 0;
}

static KeywordNode *KeywordPush(KeywordNode *Head, const char *Word)
{
    KeywordNode *Node = NULL;

    if (Word == NULL) {
        return Head;
    }

    Node = calloc(1U, sizeof(*Node));
    if (Node == NULL) {
        perror("calloc");
        KeywordFree(Head);
        exit(EXIT_FAILURE);
    }

    if (CopyKeyword(Node->Word, Word) != 0) {
        fprintf(stderr, "Keyword is too long: %s\n", Word);
        free(Node);
        KeywordFree(Head);
        exit(EXIT_FAILURE);
    }

    Node->Next = Head;
    return Node;
}

static KeywordNode *KeywordLoad(const char *Filename)
{
    FILE *Fp = NULL;
    KeywordNode *Head = NULL;
    char Line[KEYWORD_CAP];
    size_t Count = 0U;

    if (Filename == NULL) {
        fprintf(stderr, "Invalid wordlist path\n");
        exit(EXIT_FAILURE);
    }

    Fp = fopen(Filename, "r");
    if (Fp == NULL) {
        perror(Filename);
        exit(EXIT_FAILURE);
    }

    while (fgets(Line, sizeof(Line), Fp) != NULL) {
        char *Term = strpbrk(Line, "\r\n");
        if (Term != NULL) {
            *Term = '\0';
        }

        if ((Line[0] == '\0') || (Line[0] == '#')) {
            continue;
        }

        Head = KeywordPush(Head, Line);
        Count++;
    }

    if (ferror(Fp) != 0) {
        perror(Filename);
        KeywordFree(Head);
        (void)fclose(Fp);
        exit(EXIT_FAILURE);
    }

    if (fclose(Fp) != 0) {
        perror(Filename);
        KeywordFree(Head);
        exit(EXIT_FAILURE);
    }

    printf("[*] Loaded %zu keyword(s) from '%s'.\n", Count, Filename);
    return Head;
}

static void KeywordPrint(const KeywordNode *Head)
{
    const KeywordNode *Node = Head;

    printf("Keywords loaded:\n");
    while (Node != NULL) {
        printf("- %s\n", Node->Word);
        Node = Node->Next;
    }
}

static void KeywordFree(KeywordNode *Head)
{
    KeywordNode *Node = Head;

    while (Node != NULL) {
        KeywordNode *Next = Node->Next;
        free(Node);
        Node = Next;
    }
}

static MatchNode *MatchPush(MatchNode *Head, const char *Keyword, unsigned long Offset, const unsigned char *ContextBefore, size_t BeforeLen, const unsigned char *ContextAfter, size_t AfterLen, size_t ContextLen)
{
    MatchNode *Node = NULL;

    if ((Keyword == NULL) || ((BeforeLen > 0U) && (ContextBefore == NULL)) || ((AfterLen > 0U) && (ContextAfter == NULL))) {
        return Head;
    }

    Node = calloc(1U, sizeof(*Node));
    if (Node == NULL) {
        perror("calloc");
        MatchFree(Head);
        exit(EXIT_FAILURE);
    }

    if (CopyKeyword(Node->Keyword, Keyword) != 0) {
        fprintf(stderr, "Keyword is too long: %s\n", Keyword);
        free(Node);
        MatchFree(Head);
        exit(EXIT_FAILURE);
    }

    Node->ContextBefore = calloc(ContextLen + 1U, sizeof(*Node->ContextBefore));
    Node->ContextAfter = calloc(ContextLen + 1U, sizeof(*Node->ContextAfter));
    if ((Node->ContextBefore == NULL) || (Node->ContextAfter == NULL)) {
        perror("calloc");
        free(Node->ContextBefore);
        free(Node->ContextAfter);
        free(Node);
        MatchFree(Head);
        exit(EXIT_FAILURE);
    }

    if (BeforeLen > 0U) {
        memcpy(Node->ContextBefore, ContextBefore, BeforeLen);
    }
    if (AfterLen > 0U) {
        memcpy(Node->ContextAfter, ContextAfter, AfterLen);
    }

    Node->Offset = Offset;
    Node->BeforeLen = BeforeLen;
    Node->AfterLen = AfterLen;
    Node->ContextLen = ContextLen;
    Node->Next = Head;

    return Node;
}

static void MatchPrintReport(const MatchNode *Head, bool HexOutput)
{
    const MatchNode *Node = Head;
    size_t Count = 1U;

    if (Node == NULL) {
        printf("[*] No matches found.\n");
        return;
    }

    while (Node != NULL) {
        printf("\n[MATCH #%zu]\n", Count);
        printf("Keyword : \"%s\"\n", Node->Keyword);
        printf("Offset  : 0x%08lX (%lu bytes from start)\n", Node->Offset, Node->Offset);
        printf("Context : ...");
        PrintPrintableBytes(Node->ContextBefore, Node->BeforeLen);
        printf("[%s]", Node->Keyword);
        PrintPrintableBytes(Node->ContextAfter, Node->AfterLen);
        printf("...\n");

        if (HexOutput) {
            printf("Hex     : ");
            PrintHexBytes(Node->ContextBefore, Node->BeforeLen);
            printf("[ ");
            for (size_t Index = 0U; Node->Keyword[Index] != '\0'; Index++) {
                printf("%02X ", (unsigned int)(unsigned char)Node->Keyword[Index]);
            }
            printf("] ");
            PrintHexBytes(Node->ContextAfter, Node->AfterLen);
            printf("\n");
        }

        Node = Node->Next;
        Count++;
    }
}

static void MatchFree(MatchNode *Head)
{
    MatchNode *Node = Head;

    while (Node != NULL) {
        MatchNode *Next = Node->Next;
        free(Node->ContextBefore);
        Node->ContextBefore = NULL;
        free(Node->ContextAfter);
        Node->ContextAfter = NULL;
        free(Node);
        Node = Next;
    }
}

static MatchNode *ScanImage(const char *ImagePath, const KeywordNode *Keywords, size_t ContextLen)
{
    FILE *Fp = NULL;
    unsigned char *Buf = NULL;
    MatchNode *Matches = NULL;
    unsigned long FilePos = 0UL;
    unsigned long ImageSize = 0UL;
    size_t BytesRead = 0U;

    Fp = OpenImage(ImagePath, &ImageSize);
    (void)ImageSize;

    Buf = calloc(CHUNK_SIZE, sizeof(*Buf));
    if (Buf == NULL) {
        perror("calloc");
        (void)fclose(Fp);
        exit(EXIT_FAILURE);
    }

    while ((BytesRead = fread(Buf, 1U, CHUNK_SIZE, Fp)) > 0U) {
        const unsigned char *End = Buf + BytesRead;

        printf("[*] Processing chunk at offset 0x%08lX (%zu bytes)\n", FilePos, BytesRead);

        for (const unsigned char *Ptr = Buf; Ptr < End; Ptr++) {
            /* Octets restants dans ce bloc. */
            size_t Remaining = (size_t)(End - Ptr);

            for (const KeywordNode *Kw = Keywords; Kw != NULL; Kw = Kw->Next) {
                size_t KeywordLen = strlen(Kw->Word);

                if ((KeywordLen == 0U) || (Remaining < KeywordLen)) {
                    continue;
                }

                /* Comparaison brute: 0 si identique. */
                if (memcmp(Ptr, Kw->Word, KeywordLen) == 0) {
                    /* Offset absolu dans l'image. */
                    unsigned long Offset = FilePos + (unsigned long)(Ptr - Buf);
                    size_t Left = (size_t)(Ptr - Buf);
                    const unsigned char *AfterStart = Ptr + KeywordLen;
                    size_t Right = (size_t)(End - AfterStart);
                    size_t BeforeLen = (Left >= ContextLen) ? ContextLen : Left;
                    size_t AfterLen = (Right >= ContextLen) ? ContextLen : Right;

                    printf("    [+] Found \"%s\" at offset 0x%08lX\n", Kw->Word, Offset);
                    Matches = MatchPush(Matches, Kw->Word, Offset, Ptr - BeforeLen, BeforeLen, AfterStart, AfterLen, ContextLen);
                }
            }
        }

        FilePos += (unsigned long)BytesRead;
    }

    if (ferror(Fp) != 0) {
        perror(ImagePath);
        MatchFree(Matches);
        Matches = NULL;
    }

    printf("[*] Total bytes read: %lu\n", FilePos);

    free(Buf);
    if (fclose(Fp) != 0) {
        perror(ImagePath);
        MatchFree(Matches);
        exit(EXIT_FAILURE);
    }

    return Matches;
}

static void PrintPrintableBytes(const unsigned char *Bytes, size_t Len)
{
    for (size_t Index = 0U; Index < Len; Index++) {
        unsigned char Ch = Bytes[Index];
        putchar(isprint((int)Ch) ? (int)Ch : '.');
    }
}

static void PrintHexBytes(const unsigned char *Bytes, size_t Len)
{
    for (size_t Index = 0U; Index < Len; Index++) {
        printf("%02X ", (unsigned int)Bytes[Index]);
    }
}
