#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <string.h>

// Структура события
typedef struct {
    int id;
    char message[100];
} Event;

// Монитор
typedef struct {
    pthread_mutex_t mutex;

    pthread_cond_t can_consume;
    pthread_cond_t can_produce;

    Event* data;

    int ready;
    int processing;
} Monitor;

// Инициализация монитора
Monitor monitor = {
    PTHREAD_MUTEX_INITIALIZER,
    PTHREAD_COND_INITIALIZER,
    PTHREAD_COND_INITIALIZER,
    NULL,
    0,
    0
};

#define EVENTS_COUNT 5

// Поток-поставщик
void* producer(void* arg) {
    for (int i = 1; i <= EVENTS_COUNT; i++) {

        sleep(1);

        Event* event = malloc(sizeof(Event));

        if (event == NULL) {
            perror("malloc");
            exit(EXIT_FAILURE);
        }

        event->id = i;
        snprintf(event->message, sizeof(event->message),
                 "Данные события №%d", i);

        pthread_mutex_lock(&monitor.mutex);

        // Ожидаем завершения обработки предыдущего события
        while (monitor.ready || monitor.processing) {
            pthread_cond_wait(
                &monitor.can_produce,
                &monitor.mutex
            );
        }

        monitor.data = event;
        monitor.ready = 1;

        printf("[Поставщик] Отправлено событие %d\n",
               event->id);
        fflush(stdout);

        pthread_cond_signal(&monitor.can_consume);

        pthread_mutex_unlock(&monitor.mutex);
    }

    return NULL;
}

// Поток-потребитель
void* consumer(void* arg) {

    for (int i = 0; i < EVENTS_COUNT; i++) {

        pthread_mutex_lock(&monitor.mutex);

        // Ожидаем появления события
        while (!monitor.ready) {
            pthread_cond_wait(
                &monitor.can_consume,
                &monitor.mutex
            );
        }

        Event* event = monitor.data;

        monitor.data = NULL;
        monitor.ready = 0;
        monitor.processing = 1;

        pthread_mutex_unlock(&monitor.mutex);

        // Обработка события
        printf("Обработка события %d: %s\n",
               event->id, event->message);
        fflush(stdout);

        pthread_mutex_lock(&monitor.mutex);

        printf("[Потребитель] Событие %d обработано\n",
               event->id);
        fflush(stdout);

        monitor.processing = 0;

        pthread_cond_signal(&monitor.can_produce);

        pthread_mutex_unlock(&monitor.mutex);

        // Освобождаем память после обработки
        free(event);
    }

    return NULL;
}

// Главная функция
int main(void) {

    pthread_t producer_thread;
    pthread_t consumer_thread;

    // Создание потоков
    pthread_create(
        &producer_thread,
        NULL,
        producer,
        NULL
    );

    pthread_create(
        &consumer_thread,
        NULL,
        consumer,
        NULL
    );

    // Ожидание завершения потоков
    pthread_join(producer_thread, NULL);
    pthread_join(consumer_thread, NULL);

    // Уничтожение объектов синхронизации
    pthread_cond_destroy(&monitor.can_consume);
    pthread_cond_destroy(&monitor.can_produce);
    pthread_mutex_destroy(&monitor.mutex);

    printf("Работа потоков завершена.\n");

    return 0;
}
