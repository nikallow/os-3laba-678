# ЛР6–8. Очереди сообщений

Вариант 31: бинарное дерево поиска, локальный таймер, `pingall`.

## Сборка

CMake 4.3+, GCC, Ninja и ZeroMQ. Зависимости (Fedora):

```sh
sudo dnf install gcc cmake ninja-build pkgconf-pkg-config zeromq-devel strace
```

```sh
cmake --preset debug
cmake --build --preset debug
```

Для сборки с ASan и UBSan используется пресет `asan`.

## Запуск

```sh
cd build/debug
./controller < ../../demo.txt
```

- `create id [parent]` - создание узла (`parent` игнорируется).
- `remove id` - удаление узла.
- `exec id start|stop|time` - управление таймером.
- `pingall` - проверка доступности.
- Ctrl+D - завершение интерактивного ввода.

## Strace

Из `build/debug`:

```sh
strace -f -tt -T -yy -s 256 -o ../../report/inc/controller.strace \
    ./controller < ../../demo.txt | tee ../../report/inc/output.txt
```

### Анализ записанной трассировки

Из корня проекта.

Создание и завершение процессов:

```sh
grep -nE '(execve|clone3?|wait4|kill|prctl)\(' report/inc/controller.strace
```

Установка IPC-соединений:

```sh
grep -nE '(bind|listen|connect|accept4?)\(' report/inc/controller.strace
```

Ввод команд и вывод результатов:

```sh
grep -nE 'read\(0<|write\(1<' report/inc/controller.strace
```

Просмотр диапазона строк из отчёта:

```sh
nl -ba report/inc/controller.strace | sed -n '250,280p'
```

## Отчёт

Из корня проекта:

```sh
docker build -t laba678-report report
docker run --rm --user "$(id -u):$(id -g)" -v "$PWD:/work:Z" laba678-report
```
