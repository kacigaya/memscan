#include <stdio.h>
#include <stdlib.h>


typedef struct list {
    int data;
    struct list* next;
} list;

list* init_list(){
    list* current = malloc(sizeof(list));
    current->data = 0;
    current->next = NULL;
    return current;
}

void add_to_list(list* head, int data){
    list* current = head;
    while(current->next != NULL){
        current = current->next;
    }
    list* new_node = malloc(sizeof(list));
    new_node->data = data;
    new_node->next = NULL;
    current->next = new_node;
}
void remove_from_list(list* head, int data){
    list* current = head;
    list* previous = NULL;
    while(current != NULL){
        if(current->data == data){
            if(previous == NULL){
                head = current->next;
            } else {
                previous->next = current->next;
            }
            free(current);
            return;
        }
        previous = current;
        current = current->next;
    }
}
void free_list(list* head){
    list* current = head;
    while(current != NULL){
        list* temp = current;
        current = current->next;
        free(temp);
    }
}
void print_list(list* head){
    list* current = head;
    while(current != NULL){
        printf("%d ", current->data);
        current = current->next;
    }
    printf("\n");
}

void main(){
    list* test = init_list();
    add_to_list(test, 10);
    print_list(test);
}