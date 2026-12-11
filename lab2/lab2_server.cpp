// Лабораторная работа: безопасная обработка TCP-подключений и сигналов.
// Для Linux / WSL. Компиляция: g++ -std=c++17 -Wall -Wextra lab2_server.cpp -o server

#include <iostream>
#include <cstring>
#include <cerrno>
#include <cstdlib>
#include <csignal>

#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>

// Обработчик сигнала не выводит текст и не делает сложную работу.
// Он только ставит флаг, который проверит основной цикл программы.
volatile sig_atomic_t was_sighup = 0;
volatile sig_atomic_t stop_requested = 0;

void signal_handler(int signal_number) {
    if (signal_number == SIGHUP) {
        was_sighup = 1;
    } else if (signal_number == SIGINT) {
        stop_requested = 1;
    }
}

int main(int argc, char* argv[]) {
    // Порт можно передать при запуске. По умолчанию используется 5555.
    int port = 5555;

    if (argc > 1) {
        char* end = nullptr;
        long value = std::strtol(argv[1], &end, 10);

        if (*argv[1] == '\0' || *end != '\0' || value < 1 || value > 65535) {
            std::cerr << "Неверный номер порта. Укажите число от 1 до 65535.\n";
            return EXIT_FAILURE;
        }
        port = static_cast<int>(value);
    }

    // 1. Создаём серверный TCP-сокет.
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    // Разрешаем повторно использовать порт после перезапуска программы.
    int reuse = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1) {
        perror("setsockopt");
        close(server_fd);
        return EXIT_FAILURE;
    }

    // 2. Задаём адрес и порт сервера.
    sockaddr_in server_address{};
    server_address.sin_family = AF_INET;
    server_address.sin_addr.s_addr = htonl(INADDR_ANY);
    server_address.sin_port = htons(static_cast<uint16_t>(port));

    if (bind(server_fd, reinterpret_cast<sockaddr*>(&server_address),
             sizeof(server_address)) == -1) {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }

    // 3. Переводим сокет в режим ожидания новых подключений.
    if (listen(server_fd, 16) == -1) {
        perror("listen");
        close(server_fd);
        return EXIT_FAILURE;
    }

    // 4. Настраиваем обработчик SIGHUP.
    struct sigaction action{};
    action.sa_handler = signal_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;

    if (sigaction(SIGHUP, &action, nullptr) == -1 ||
        sigaction(SIGINT, &action, nullptr) == -1) {
        perror("sigaction");
        close(server_fd);
        return EXIT_FAILURE;
    }

    // 5. Блокируем сигналы в обычном коде.
    // Во время pselect() будет временно использоваться исходная маска,
    // поэтому сигнал сможет разбудить программу, пока она ждёт события.
    sigset_t blocked_mask;
    sigset_t original_mask;
    sigemptyset(&blocked_mask);
    sigaddset(&blocked_mask, SIGHUP);
    sigaddset(&blocked_mask, SIGINT);

    if (sigprocmask(SIG_BLOCK, &blocked_mask, &original_mask) == -1) {
        perror("sigprocmask");
        close(server_fd);
        return EXIT_FAILURE;
    }

    // Здесь хранится единственный клиент, которого мы оставляем подключённым.
    // Значение -1 означает, что сейчас клиента нет.
    int client_fd = -1;

    std::cout << "Сервер запущен. Порт: " << port << std::endl;
    std::cout << "Для проверки сигнала отправьте процессу SIGHUP.\n";

    bool running = true;

    while (running) {
        // 6. Перед каждым pselect() заново создаём набор дескрипторов.
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(server_fd, &read_fds);

        int max_fd = server_fd;

        // Запоминаем клиентский сокет, который добавили в набор.
        // Это важно: новый клиент, принятый ниже, ещё не проверялся pselect().
        int monitored_client_fd = client_fd;

        if (monitored_client_fd != -1) {
            FD_SET(monitored_client_fd, &read_fds);
            if (monitored_client_fd > max_fd) {
                max_fd = monitored_client_fd;
            }
        }

        // 7. Ждём подключение, данные клиента или сигнал.
        int result = pselect(max_fd + 1, &read_fds, nullptr, nullptr,
                             nullptr, &original_mask);

        // Проверяем флаг после возвращения из pselect().
        if (was_sighup) {
            std::cout << "Получен сигнал SIGHUP! Сервер продолжает работу.\n";
            was_sighup = 0;
        }

        if (stop_requested) {
            std::cout << "Получен Ctrl+C. Завершаем сервер...\n";
            break;
        }

        if (result == -1) {
            if (errno == EINTR) {
                // pselect() был прерван сигналом. Начинаем новый проход цикла.
                continue;
            }
            perror("pselect");
            break;
        }

        // 8. Проверяем, появилось ли новое подключение.
        if (FD_ISSET(server_fd, &read_fds)) {
            int new_client_fd = accept(server_fd, nullptr, nullptr);

            if (new_client_fd == -1) {
                if (errno != EINTR) {
                    perror("accept");
                }
            } else {
                std::cout << "Подключился новый клиент.\n";

                if (client_fd == -1) {
                    // Свободно место — оставляем этого клиента.
                    client_fd = new_client_fd;
                    std::cout << "Клиент сохранён. Можно отправлять данные.\n";
                } else {
                    // Один клиент уже подключён — нового сразу отключаем.
                    std::cout << "Другой клиент уже подключён. Новое соединение закрыто.\n";
                    close(new_client_fd);
                }
            }
        }

        // 9. Проверяем данные только у того клиента, который ожидался pselect().
        if (monitored_client_fd != -1 &&
            FD_ISSET(monitored_client_fd, &read_fds)) {
            char buffer[1024];
            ssize_t received = recv(monitored_client_fd, buffer, sizeof(buffer), 0);

            if (received > 0) {
                std::cout << "Получено байтов: " << received << std::endl;
            } else if (received == 0) {
                // recv() вернул 0 — клиент корректно закрыл соединение.
                std::cout << "Клиент отключился.\n";
                close(monitored_client_fd);
                client_fd = -1;
            } else {
                if (errno == EINTR) {
                    // Чтение прервано: оставляем соединение и продолжаем цикл.
                    continue;
                }
                perror("recv");
                close(monitored_client_fd);
                client_fd = -1;
            }
        }
    }

    // 10. Закрываем сокеты и восстанавливаем исходную маску сигналов.
    if (client_fd != -1) {
        close(client_fd);
    }
    close(server_fd);
    sigprocmask(SIG_SETMASK, &original_mask, nullptr);

    std::cout << "Сервер завершил работу.\n";
    return EXIT_SUCCESS;
}
