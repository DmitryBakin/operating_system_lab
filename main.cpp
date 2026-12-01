
#include <iostream>
#include <pthread.h>
#include <unistd.h>
#include <string>

// Данные события. Объект не сериализуется,
// а передаётся между потоками по указателю.
class Event {
public:
    int id;
    std::string message;

    Event(int id, const std::string& message)
        : id(id), message(message) {}

    void process() {
        // Обработка события
        std::cout << "Обработка события " << id
                  << ": " << message << std::endl;
    }
};

// Монитор
class Monitor {
private:
    pthread_mutex_t mutex;

    pthread_cond_t can_consume;
    pthread_cond_t can_produce;

    Event* data;
    bool ready;
    bool processing;

public:
    Monitor()
        : data(nullptr),
          ready(false),
          processing(false) {

        pthread_mutex_init(&mutex, nullptr);
        pthread_cond_init(&can_consume, nullptr);
        pthread_cond_init(&can_produce, nullptr);
    }

    // Поток-поставщик
    void provide(Event* event) {
        pthread_mutex_lock(&mutex);

        // Ждём завершения предыдущего события
        while (ready || processing) {
            pthread_cond_wait(&can_produce, &mutex);
        }

        data = event;
        ready = true;

        std::cout << "[Поставщик] Отправлено событие "
                  << event->id << std::endl;

        pthread_cond_signal(&can_consume);

        pthread_mutex_unlock(&mutex);
    }

    // Поток-потребитель
    Event* consume() {
        pthread_mutex_lock(&mutex);

        // Ожидаем появления события
        while (!ready) {
            pthread_cond_wait(&can_consume, &mutex);
        }

        Event* event = data;
        data = nullptr;

        ready = false;
        processing = true;

        pthread_mutex_unlock(&mutex);

        // Обрабатываем данные вне критической секции
        event->process();

        pthread_mutex_lock(&mutex);

        std::cout << "[Потребитель] Событие "
                  << event->id << " обработано"
                  << std::endl;

        processing = false;

        pthread_cond_signal(&can_produce);

        pthread_mutex_unlock(&mutex);

        return event;
    }

    ~Monitor() {
        pthread_mutex_destroy(&mutex);
        pthread_cond_destroy(&can_consume);
        pthread_cond_destroy(&can_produce);
    }
};

const int EVENTS_COUNT = 5;

Monitor monitor;

// Функция потока-поставщика
void* producer(void*) {
    for (int i = 1; i <= EVENTS_COUNT; ++i) {
        sleep(1);

        Event* event = new Event(
            i, "Данные события №" + std::to_string(i)
        );

        monitor.provide(event);
    }

    return nullptr;
}

// Функция потока-потребителя
void* consumer(void*) {
    for (int i = 0; i < EVENTS_COUNT; ++i) {
        Event* event = monitor.consume();

        // Потребитель освобождает память
        delete event;
    }

    return nullptr;
}

int main() {
    pthread_t producer_thread;
    pthread_t consumer_thread;

    pthread_create(
        &producer_thread, nullptr, producer, nullptr
    );

    pthread_create(
        &consumer_thread, nullptr, consumer, nullptr
    );

    pthread_join(producer_thread, nullptr);
    pthread_join(consumer_thread, nullptr);

    std::cout << "Работа потоков завершена."
              << std::endl;

    return 0;
}
