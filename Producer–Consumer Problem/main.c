#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <errno.h>
#include <limits.h>
#include <ctype.h>
#include <string.h>

#define INPUT_SIZE 1200000

typedef struct {
    int *buffer;
    int capacity;
    int front;
    int rear;
    int count;
    int *data;
    int total;
    int consumed;
    long long sum;
    int done;
    pthread_mutex_t mutex;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;
} SharedBuffer;

typedef struct {
    int start_index;
    int end_index;
} ProducerTask;

SharedBuffer shared_buffer;

int readLine(char *line,size_t size){

    if(fgets(line,(int)size,stdin)==NULL){
        return 0;
    }

    size_t length=strlen(line);

    if(length>0&&line[length-1]=='\n'){
        line[length-1]='\0';
        return 1;
    }

    if(feof(stdin)){
        return 1;
    }

    int ch=getchar();

    if(ch=='\n'||ch==EOF){
        return 1;
    }

    while(ch!='\n'&&ch!=EOF){
        ch=getchar();
    }

    return 0;
}

int parseLine(char *line,int *array,int count){

    char *ptr=line;

    for(int i=0;i<count;i++){

        while(isspace((unsigned char)*ptr)){
            ptr++;
        }

        if(*ptr=='\0'){
            return 0;
        }

        errno=0;

        char *end;
        long number=strtol(ptr,&end,10);

        if(ptr==end||errno==ERANGE||number<1||number>INT_MAX){
            return 0;
        }

        array[i]=(int)number;
        ptr=end;
    }

    while(isspace((unsigned char)*ptr)){
        ptr++;
    }

    return *ptr=='\0';
}

int initializeBuffer(int capacity,int *data,int total){

    shared_buffer.buffer=malloc((size_t)capacity*sizeof(int));
    if(shared_buffer.buffer==NULL){
        return 0;
    }

    shared_buffer.capacity=capacity;
    shared_buffer.front=0;
    shared_buffer.rear=0;
    shared_buffer.count=0;
    shared_buffer.data=data;
    shared_buffer.total=total;
    shared_buffer.consumed=0;
    shared_buffer.sum=0;
    shared_buffer.done=0;

    if(pthread_mutex_init(&shared_buffer.mutex,NULL)!=0){
        free(shared_buffer.buffer);
        shared_buffer.buffer=NULL;
        return 0;
    }

    if(pthread_cond_init(&shared_buffer.not_full,NULL)!=0){
        pthread_mutex_destroy(&shared_buffer.mutex);
        free(shared_buffer.buffer);
        shared_buffer.buffer=NULL;
        return 0;
    }

    if(pthread_cond_init(&shared_buffer.not_empty,NULL)!=0){
        pthread_cond_destroy(&shared_buffer.not_full);
        pthread_mutex_destroy(&shared_buffer.mutex);
        free(shared_buffer.buffer);
        shared_buffer.buffer=NULL;
        return 0;
    }

    return 1;
}

void insert(int value){

    pthread_mutex_lock(&shared_buffer.mutex);

    while(shared_buffer.count==shared_buffer.capacity){
        pthread_cond_wait(&shared_buffer.not_full,&shared_buffer.mutex);
    }

    shared_buffer.buffer[shared_buffer.rear]=value;
    shared_buffer.rear=(shared_buffer.rear+1)%shared_buffer.capacity;
    shared_buffer.count++;
    pthread_cond_signal(&shared_buffer.not_empty);
    pthread_mutex_unlock(&shared_buffer.mutex);
}

int removeElement(){
    pthread_mutex_lock(&shared_buffer.mutex);

    while(shared_buffer.count==0&&!shared_buffer.done){
        pthread_cond_wait(&shared_buffer.not_empty,&shared_buffer.mutex);
    }

    if(shared_buffer.count==0&&shared_buffer.done){
        pthread_mutex_unlock(&shared_buffer.mutex);
        return -1;
    }

    int value=shared_buffer.buffer[shared_buffer.front];
    shared_buffer.front=(shared_buffer.front+1)%shared_buffer.capacity;
    shared_buffer.count--;
    shared_buffer.consumed++;
    shared_buffer.sum+=value;
    pthread_cond_signal(&shared_buffer.not_full);
    pthread_mutex_unlock(&shared_buffer.mutex);
    return value;

}


void *produce(void *arg){

    ProducerTask *task=arg;

    for(int i=task->start_index;i<task->end_index;i++){
        insert(shared_buffer.data[i]);
    }

    return NULL;
}

void *consume(void *arg){

    (void)arg;

    while(removeElement()!=-1){
    }
    return NULL;
}

void destroyBuffer(){

    pthread_cond_destroy(&shared_buffer.not_empty);
    pthread_cond_destroy(&shared_buffer.not_full);
    pthread_mutex_destroy(&shared_buffer.mutex);
    free(shared_buffer.buffer);
}

int main(){

    char input_line[INPUT_SIZE];
    int parameters[4];
    
    if(!readLine(input_line,sizeof(input_line))||!parseLine(input_line,parameters,4)){
        fprintf(stderr,"Invalid input format.\n");
        return EXIT_FAILURE;
    }

    int total_elements=parameters[0];
    int producer_count=parameters[1];
    int consumer_count=parameters[2];
    int buffer_capacity=parameters[3];

    if(total_elements>100000||producer_count>10||consumer_count>10||buffer_capacity>1000){
        fprintf(stderr,"Input exceeds allowed constraints.\n");
        return EXIT_FAILURE;
    }

    int *input_data=malloc((size_t)total_elements*sizeof(int));

    if(input_data==NULL){
        perror("malloc");
        return EXIT_FAILURE;
    }

    if(!readLine(input_line,sizeof(input_line))||!parseLine(input_line,input_data,total_elements)){
        fprintf(stderr,"Invalid data elements.\n");
        free(input_data);
        return EXIT_FAILURE;
    }

    if(!initializeBuffer(buffer_capacity,input_data,total_elements)){
        fprintf(stderr,"Buffer initialization failed.\n");
        free(input_data);
        return EXIT_FAILURE;
    }

    pthread_t producer_threads[producer_count];
    pthread_t consumer_threads[consumer_count];
    ProducerTask producer_tasks[producer_count];

    int producers_created=0;
    int consumers_created=0;
    int chunk_size=total_elements/producer_count;
    int remainder=total_elements%producer_count;
    int start_index=0;

    for(int i=0;i<consumer_count;i++){
        if(pthread_create(&consumer_threads[i],NULL,consume,NULL)!=0){
            fprintf(stderr,"Consumer creation failed.\n");
            goto cleanup;
        }
        consumers_created++;
    }

    for(int i=0;i<producer_count;i++){
        int task_size=chunk_size+(i<remainder);
        producer_tasks[i].start_index=start_index;
        producer_tasks[i].end_index=start_index+task_size;
        start_index+=task_size;
        if(pthread_create(&producer_threads[i],NULL,produce,&producer_tasks[i])!=0){
            fprintf(stderr,"Producer creation failed.\n");
            goto cleanup;
        }
        producers_created++;
    }


    for(int i=0;i<producers_created;i++){
        pthread_join(producer_threads[i],NULL);
    }

    pthread_mutex_lock(&shared_buffer.mutex);
    shared_buffer.done=1;
    pthread_cond_broadcast(&shared_buffer.not_empty);
    pthread_mutex_unlock(&shared_buffer.mutex);
    
    for(int i=0;i<consumers_created;i++){
        pthread_join(consumer_threads[i],NULL);
    }

    printf("Total elements consumed: %d\n",shared_buffer.consumed);
    printf("Sum of elements: %lld\n",shared_buffer.sum);
    destroyBuffer();
    free(input_data);
    return EXIT_SUCCESS;

cleanup:
    for(int i=0;i<producers_created;i++){
        pthread_join(producer_threads[i],NULL);
    }

    pthread_mutex_lock(&shared_buffer.mutex);
    shared_buffer.done=1;
    pthread_cond_broadcast(&shared_buffer.not_empty);
    pthread_cond_broadcast(&shared_buffer.not_full);
    pthread_mutex_unlock(&shared_buffer.mutex);
    
    for(int i=0;i<consumers_created;i++){
        pthread_join(consumer_threads[i],NULL);
    }

    destroyBuffer();
    free(input_data);
    return EXIT_FAILURE;

}