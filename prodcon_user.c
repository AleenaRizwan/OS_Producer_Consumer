// prodcon_user.c - Producer-Consumer with PRIORITY items (CS311, GIKI)
//
// Bounded buffer shared by producer and consumer threads.
//   empty : semaphore, counts free slots   (starts at BUFFER_SIZE)
//   full  : semaphore, counts filled slots (starts at 0)
//   mutex : protects the two queues
//
// Unique part: every item is HIGH or NORMAL priority. The buffer is two
// queues (high and normal) that share the same capacity. A consumer always
// takes from the HIGH queue first, so urgent items skip ahead.
//
// Every produce/consume is reported to the kernel through our own system
// calls, and the kernel keeps the counters (see kernel/prodcon.c).
//
// Usage: ./prodcon <producers> <consumers> <buffer_size> <items_per_producer>
// Example: ./prodcon 2 2 5 10

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <semaphore.h>
#include <sys/syscall.h>

// ---- system call numbers: CHANGE THESE to match your syscall table ----
#ifndef SYS_PC_BASE
#define SYS_PC_BASE 473
#endif
#define SYS_PC_PRODUCE_LOG (SYS_PC_BASE + 0)
#define SYS_PC_CONSUME_LOG (SYS_PC_BASE + 1)
#define SYS_PC_GET_STATS   (SYS_PC_BASE + 2)

#define HIGH   1
#define NORMAL 0
#define MAX_BUFFER 50

struct item {
	int value;
	int priority;
};

// two circular queues that share one capacity
struct item high_q[MAX_BUFFER];
struct item normal_q[MAX_BUFFER];
int high_front = 0, high_rear = 0, high_count = 0;
int normal_front = 0, normal_rear = 0, normal_count = 0;

int buffer_size, items_per_producer, num_producers, num_consumers;
int next_item = 1;

sem_t empty, full;
pthread_mutex_t mutex;

void *producer(void *arg)
{
	int id = *(int *)arg;
	int i;

	for (i = 0; i < items_per_producer; i++) {
		struct item it;

		sem_wait(&empty);
		pthread_mutex_lock(&mutex);

		it.value = next_item++;
		it.priority = (rand() % 3 == 0) ? HIGH : NORMAL;   // about 1 in 3 is HIGH

		if (it.priority == HIGH) {
			high_q[high_rear] = it;
			high_rear = (high_rear + 1) % buffer_size;
			high_count++;
		} else {
			normal_q[normal_rear] = it;
			normal_rear = (normal_rear + 1) % buffer_size;
			normal_count++;
		}
		printf("Producer %d produced item %3d [%-6s]  buffer: %d HIGH, %d NORMAL\n",
		       id, it.value, it.priority == HIGH ? "HIGH" : "NORMAL",
		       high_count, normal_count);

		syscall(SYS_PC_PRODUCE_LOG, id, it.value, it.priority);

		pthread_mutex_unlock(&mutex);
		sem_post(&full);

		usleep(100000);   // 0.1 s: producers are faster than consumers
	}
	return NULL;
}

void *consumer(void *arg)
{
	int id = *(int *)arg;
	int total = num_producers * items_per_producer;
	int my_share = total / num_consumers;
	int i;

	if (id <= total % num_consumers)   // spread the remainder
		my_share++;

	for (i = 0; i < my_share; i++) {
		struct item it;

		sem_wait(&full);
		pthread_mutex_lock(&mutex);

		if (high_count > 0) {             // HIGH priority first
			it = high_q[high_front];
			high_front = (high_front + 1) % buffer_size;
			high_count--;
		} else {
			it = normal_q[normal_front];
			normal_front = (normal_front + 1) % buffer_size;
			normal_count--;
		}
		printf("        Consumer %d consumed item %3d [%-6s]  buffer: %d HIGH, %d NORMAL\n",
		       id, it.value, it.priority == HIGH ? "HIGH" : "NORMAL",
		       high_count, normal_count);

		syscall(SYS_PC_CONSUME_LOG, id, it.value, it.priority);

		pthread_mutex_unlock(&mutex);
		sem_post(&empty);

		usleep(300000);   // 0.3 s: slower, so the buffer fills up
	}
	return NULL;
}

int main(int argc, char *argv[])
{
	pthread_t prod[20], cons[20];
	int prod_id[20], cons_id[20];
	int stats[4];
	int i;

	if (argc != 5) {
		printf("Usage: %s <producers> <consumers> <buffer_size> <items_per_producer>\n", argv[0]);
		printf("Example: %s 2 2 5 10\n", argv[0]);
		return 1;
	}
	num_producers = atoi(argv[1]);
	num_consumers = atoi(argv[2]);
	buffer_size = atoi(argv[3]);
	items_per_producer = atoi(argv[4]);

	if (num_producers < 1 || num_producers > 20 || num_consumers < 1 || num_consumers > 20 ||
	    buffer_size < 1 || buffer_size > MAX_BUFFER || items_per_producer < 1) {
		printf("Error: producers/consumers 1-20, buffer_size 1-%d, items >= 1\n", MAX_BUFFER);
		return 1;
	}

	// reset the kernel counters; -1 means our syscalls are not in this kernel
	if (syscall(SYS_PC_GET_STATS, stats, 1) == -1) {
		perror("pc_get_stats");
		printf("Are you booted into the custom kernel? Is SYS_PC_BASE correct?\n");
		return 1;
	}

	srand(getpid());
	sem_init(&empty, 0, buffer_size);
	sem_init(&full, 0, 0);
	pthread_mutex_init(&mutex, NULL);

	printf("Producers: %d  Consumers: %d  Buffer size: %d  Items per producer: %d\n\n",
	       num_producers, num_consumers, buffer_size, items_per_producer);

	for (i = 0; i < num_producers; i++) {
		prod_id[i] = i + 1;
		pthread_create(&prod[i], NULL, producer, &prod_id[i]);
	}
	for (i = 0; i < num_consumers; i++) {
		cons_id[i] = i + 1;
		pthread_create(&cons[i], NULL, consumer, &cons_id[i]);
	}
	for (i = 0; i < num_producers; i++)
		pthread_join(prod[i], NULL);
	for (i = 0; i < num_consumers; i++)
		pthread_join(cons[i], NULL);

	// read the counters the kernel kept
	syscall(SYS_PC_GET_STATS, stats, 0);
	printf("\n--- Statistics from the kernel (sys_pc_get_stats) ---\n");
	printf("HIGH   produced: %d   consumed: %d\n", stats[0], stats[2]);
	printf("NORMAL produced: %d   consumed: %d\n", stats[1], stats[3]);
	printf("Total  produced: %d   consumed: %d\n", stats[0] + stats[1], stats[2] + stats[3]);

	sem_destroy(&empty);
	sem_destroy(&full);
	pthread_mutex_destroy(&mutex);
	return 0;
}
