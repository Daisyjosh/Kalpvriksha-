// Time Complexity: O(1) average for get() and put()
// Space Complexity: O(N), where N is the cache capacity

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HASH_TABLE_SIZE 2003
#define BUFFER_SIZE 1024

typedef struct Node{
    int key;
    char *data;
    struct Node *prev;
    struct Node *next;
}Node;

typedef struct HashEntry{
    int key;
    Node *node;
    struct HashEntry *next;
}HashEntry;

typedef struct Cache{
    int capacity;
    int size;
    Node *head;
    Node *tail;
    HashEntry *hashTable[HASH_TABLE_SIZE];
}Cache;

char *copyString(const char *str){
    char *copy=malloc(strlen(str)+1);
    if(copy==NULL){
        exit(EXIT_FAILURE);
    }
    strcpy(copy,str);
    return copy;
}

int hashFunction(int key){
    int index=key%HASH_TABLE_SIZE;
    if(index<0){
        index+=HASH_TABLE_SIZE;
    }
    return index;
}

HashEntry *searchHashMap(Cache *cache,int key){
    int index=hashFunction(key);
    HashEntry *current=cache->hashTable[index];
    while(current!=NULL){
        if(current->key==key){
            return current;
        }
        current=current->next;
    }
    return NULL;
}

void insertHashMap(Cache *cache,int key,Node *node){
    int index=hashFunction(key);
    HashEntry *entry=malloc(sizeof(HashEntry));
    if(entry==NULL){
        exit(EXIT_FAILURE);
    }
    entry->key=key;
    entry->node=node;
    entry->next=cache->hashTable[index];
    cache->hashTable[index]=entry;
}

void removeHashMap(Cache *cache,int key){
    int index=hashFunction(key);
    HashEntry *current=cache->hashTable[index];
    HashEntry *previous=NULL;
    while(current!=NULL){
        if(current->key==key){
            if(previous==NULL){
                cache->hashTable[index]=current->next;
            }
            else{
                previous->next=current->next;
            }
            free(current);
            return;
        }
        previous=current;
        current=current->next;
    }
}

void insertAtHead(Cache *cache,Node *node){
    node->prev=NULL;
    node->next=cache->head;
    if(cache->head!=NULL){
        cache->head->prev=node;
    }
    else{
        cache->tail=node;
    }
    cache->head=node;
}

void removeNode(Cache *cache,Node *node){
    if(node->prev!=NULL){
        node->prev->next=node->next;
    }
    else{
        cache->head=node->next;
    }
    if(node->next!=NULL){
        node->next->prev=node->prev;
    }
    else{
        cache->tail=node->prev;
    }
    node->prev=NULL;
    node->next=NULL;
}

void moveToHead(Cache *cache,Node *node){
    if(cache->head==node){
        return;
    }
    removeNode(cache,node);
    insertAtHead(cache,node);
}

Node *removeTail(Cache *cache){
    if(cache->tail==NULL){
        return NULL;
    }
    Node *node=cache->tail;
    removeNode(cache,node);
    return node;
}

Cache *createCache(int capacity){
    if(capacity<=0 || capacity>1000){
        return NULL;
    }
    Cache *cache=calloc(1,sizeof(Cache));
    if(cache==NULL){
        exit(EXIT_FAILURE);
    }
    cache->capacity=capacity;
    cache->size=0;
    cache->head=NULL;
    cache->tail=NULL;
    return cache;
}

char *get(Cache *cache,int key){
    if(cache==NULL){
        return NULL;
    }
    HashEntry *entry=searchHashMap(cache,key);
    if(entry==NULL){
        return NULL;
    }
    Node *node=entry->node;
    moveToHead(cache,node);
    return node->data;
}

void put(Cache *cache,int key,const char *data){
    if(cache==NULL||data==NULL){
        return;
    }
    HashEntry *entry=searchHashMap(cache,key);
    if(entry!=NULL){
        Node *node=entry->node;
        free(node->data);
        node->data=copyString(data);
        moveToHead(cache,node);
        return;
    }
    Node *node=malloc(sizeof(Node));
    if(node==NULL){
        exit(EXIT_FAILURE);
    }
    node->key=key;
    node->data=copyString(data);
    node->prev=NULL;
    node->next=NULL;
    insertAtHead(cache,node);
    insertHashMap(cache,key,node);
    cache->size++;
    if(cache->size>cache->capacity){
        Node *victim=removeTail(cache);
        removeHashMap(cache,victim->key);
        free(victim->data);
        free(victim);
        cache->size--;
    }
}

void destroyCache(Cache *cache){
    if(cache==NULL){
        return;
    }
    Node *current=cache->head;
    while(current!=NULL){
        Node *next=current->next;
        free(current->data);
        free(current);
        current=next;
    }
    for(int i=0;i<HASH_TABLE_SIZE;i++){
        HashEntry *entry=cache->hashTable[i];
        while(entry!=NULL){
            HashEntry *next=entry->next;
            free(entry);
            entry=next;
        }
    }
    free(cache);
}

int main(){
    Cache *cache=NULL;
    char input[BUFFER_SIZE];
    while(fgets(input,sizeof(input),stdin)!=NULL){
        char command[50];
        int key,capacity;
        input[strcspn(input,"\n")]='\0';
        if(sscanf(input,"%49s",command)!=1){
            continue;
        }
        if(strcmp(command,"exit")==0){
            break;
        }
        if(strcmp(command,"createCache")==0){
            if(sscanf(input,"%49s %d",command,&capacity)==2){
                destroyCache(cache);
                cache=createCache(capacity);
            }
        }
        else if(strcmp(command,"put")==0){
            char data[BUFFER_SIZE];
            if(sscanf(input,"%49s %d %1023s",command,&key,data)==3){
                put(cache,key,data);
            }
        }
        else if(strcmp(command,"get")==0){
            if(sscanf(input,"%49s %d",command,&key)==2){
                char *result=get(cache,key);
                if(result==NULL){
                    printf("NULL\n");
                }
                else{
                    printf("%s\n",result);
                }
            }
        }
    }
    destroyCache(cache);
    return 0;
}