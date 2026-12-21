// TIME COMPLEXITY: O(N)
// SPACE COMPLEXITY: O(N+S)
// N = Total number of input elements
// S = Capacity of the shared circular buffer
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

int readLine(char *input_line,size_t buffer_size){

    if(fgets(input_line,(int)buffer_size,stdin)==NULL){
        return 0;
    }

    size_t line_length=strlen(input_line);

    if(line_length>0&&input_line[line_length-1]=='\n'){
        input_line[line_length-1]='\0';
        return 1;
    }

    if(feof(stdin)){
        return 1;
    }

    int input_character=getchar();

    if(input_character=='\n'||input_character==EOF){
        return 1;
    }

    while(input_character!='\n'&&input_character!=EOF){
        input_character=getchar();
    }

    return 0;
}

int parseLine(char *input_line,int *input_array,int element_count){

    char *current_position=input_line;

    for(int element_index=0;element_index<element_count;element_index++){

        while(isspace((unsigned char)*current_position)){
            current_position++;
        }

        if(*current_position=='\0'){
            return 0;
        }

        errno=0;

        char *number_end;
        long parsed_number=strtol(current_position,&number_end,10);

        if(current_position==number_end||errno==ERANGE||parsed_number<1||parsed_number>INT_MAX){
            return 0;
        }

        input_array[element_index]=(int)parsed_number;
        current_position=number_end;
    }

    while(isspace((unsigned char)*current_position)){
        current_position++;
    }

    return *current_position=='\0';
}

int initializeBuffer(int buffer_capacity,int *input_data,int total_elements){

    shared_buffer.buffer=malloc((size_t)buffer_capacity*sizeof(int));
    if(shared_buffer.buffer==NULL){
        return 0;
    }

    shared_buffer.capacity=buffer_capacity;
    shared_buffer.front=0;
    shared_buffer.rear=0;
    shared_buffer.count=0;
    shared_buffer.data=input_data;
    shared_buffer.total=total_elements;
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

void insert(int element_value){

    pthread_mutex_lock(&shared_buffer.mutex);

    while(shared_buffer.count==shared_buffer.capacity){
        pthread_cond_wait(&shared_buffer.not_full,&shared_buffer.mutex);
    }

    shared_buffer.buffer[shared_buffer.rear]=element_value;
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

    int removed_element=shared_buffer.buffer[shared_buffer.front];
    shared_buffer.front=(shared_buffer.front+1)%shared_buffer.capacity;
    shared_buffer.count--;
    shared_buffer.consumed++;
    shared_buffer.sum+=removed_element;
    pthread_cond_signal(&shared_buffer.not_full);
    pthread_mutex_unlock(&shared_buffer.mutex);
    return removed_element;

}


void *produce(void *thread_argument){

    ProducerTask *producer_task=thread_argument;

    for(int element_index=producer_task->start_index;element_index<producer_task->end_index;element_index++){
        insert(shared_buffer.data[element_index]);
    }

    return NULL;
}

void *consume(void *thread_argument){

    (void)thread_argument;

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
    int next_start_index=0;

    for(int consumer_index=0;consumer_index<consumer_count;consumer_index++){
        if(pthread_create(&consumer_threads[consumer_index],NULL,consume,NULL)!=0){
            fprintf(stderr,"Consumer creation failed.\n");
            goto cleanup;
        }
        consumers_created++;
    }

    for(int producer_index=0;producer_index<producer_count;producer_index++){
        int task_size=chunk_size+(producer_index<remainder);
        producer_tasks[producer_index].start_index=next_start_index;
        producer_tasks[producer_index].end_index=next_start_index+task_size;
        next_start_index+=task_size;
        if(pthread_create(&producer_threads[producer_index],NULL,produce,&producer_tasks[producer_index])!=0){
            fprintf(stderr,"Producer creation failed.\n");
            goto cleanup;
        }
        producers_created++;
    }


    for(int producer_index=0;producer_index<producers_created;producer_index++){
        pthread_join(producer_threads[producer_index],NULL);
    }

    pthread_mutex_lock(&shared_buffer.mutex);
    shared_buffer.done=1;
    pthread_cond_broadcast(&shared_buffer.not_empty);
    pthread_mutex_unlock(&shared_buffer.mutex);

    for(int consumer_index=0;consumer_index<consumers_created;consumer_index++){
        pthread_join(consumer_threads[consumer_index],NULL);
    }

    printf("Total elements consumed: %d\n",shared_buffer.consumed);
    printf("Sum of elements: %lld\n",shared_buffer.sum);
    destroyBuffer();
    free(input_data);
    return EXIT_SUCCESS;

cleanup:
    for(int producer_index=0;producer_index<producers_created;producer_index++){
        pthread_join(producer_threads[producer_index],NULL);
    }

    pthread_mutex_lock(&shared_buffer.mutex);
    shared_buffer.done=1;
    pthread_cond_broadcast(&shared_buffer.not_empty);
    pthread_cond_broadcast(&shared_buffer.not_full);
    pthread_mutex_unlock(&shared_buffer.mutex);

    for(int consumer_index=0;consumer_index<consumers_created;consumer_index++){
        pthread_join(consumer_threads[consumer_index],NULL);
    }

    destroyBuffer();
    free(input_data);
    return EXIT_FAILURE;

}