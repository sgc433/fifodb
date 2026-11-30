#include "base.h"

#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

/* fd = -1 обозначает, что текущая база данных закрыта. */
static struct dbinfo current_db = {'\0', -1, 0};

/* Закрывает текущую базу и сбрасывает ее состояние.
 * Возвращает 0 при успехе или отсутствии открытого файла, -1 при ошибке close.
 */
static int close_current_db(void)
{
    int result = 0;

    if (current_db.fd != -1 && close(current_db.fd) == -1) {
        result = -1;
    }

    current_db.name = '\0';
    current_db.fd = -1;
    current_db.recsize = 0;

    return result;
}

/* Открывает базу fname с размером записи recsize.
 * fname должен быть непустой строкой длиной менее 127 символов, recsize > 0.
 * Возвращает 0 при успехе и -1 при неверных аргументах или ошибке close/open.
 */
int dbuse(char *fname, int recsize)
{
    size_t name_length = 0;
    int fd;

    if (fname == NULL || recsize <= 0) {
        return -1;
    }

    while (name_length < 127 && fname[name_length] != '\0') {
        name_length++;
    }
    if (name_length == 0 || name_length >= 127) {
        return -1;
    }

    if (close_current_db() == -1) {
        return -1;
    }

    fd = open(fname, O_RDWR | O_CREAT, 0666);
    if (fd == -1) {
        return -1;
    }

    /* Поле name по заданному интерфейсу имеет размер одного символа. */
    current_db.name = fname[0];
    current_db.fd = fd;
    current_db.recsize = recsize;

    return 0;
}

/* Закрывает текущую базу, если она открыта, и сбрасывает состояние модуля.
 * Функция ничего не возвращает; ошибка close проверяется внутри модуля.
 */
void dbclose(void)
{
    (void)close_current_db();
}

/* Перемещает файловый указатель к записи с номером number (нумерация с нуля).
 * Возвращает 0 при успехе и -1, если база закрыта, номер вне диапазона
 * или системный вызов lseek завершился ошибкой.
 */
int dbgoto(int number)
{
    int record_count;
    off_t offset;

    if (current_db.fd == -1 || current_db.recsize <= 0 || number < 0) {
        return -1;
    }

    record_count = dbreccount();
    if (record_count == -1 || number >= record_count) {
        return -1;
    }

    offset = (off_t)number * (off_t)current_db.recsize;
    if (lseek(current_db.fd, offset, SEEK_SET) == (off_t)-1) {
        return -1;
    }

    return 0;
}

/* Возвращает число полных записей, сохраняя исходную позицию файла.
 * Возвращает -1, если база закрыта или любой вызов lseek завершился ошибкой.
 */
int dbreccount(void)
{
    off_t original_position;
    off_t file_size;
    off_t record_count;

    if (current_db.fd == -1 || current_db.recsize <= 0) {
        return -1;
    }

    original_position = lseek(current_db.fd, 0, SEEK_CUR);
    if (original_position == (off_t)-1) {
        return -1;
    }

    file_size = lseek(current_db.fd, 0, SEEK_END);
    if (file_size == (off_t)-1) {
        if (lseek(current_db.fd, original_position, SEEK_SET) == (off_t)-1) {
            return -1;
        }
        return -1;
    }

    if (lseek(current_db.fd, original_position, SEEK_SET) == (off_t)-1) {
        return -1;
    }

    record_count = file_size / (off_t)current_db.recsize;
    if (record_count > INT_MAX) {
        return -1;
    }

    return (int)record_count;
}

/* Считывает одну запись из текущей позиции в dest.
 * dest должен указывать на буфер размером не менее recsize байт.
 * Возвращает 0 при полном чтении и -1 при неверных аргументах,
 * ошибке read или чтении меньшего числа байт, чем размер записи.
 */
int dbread(void *dest)
{
    ssize_t bytes_read;

    if (current_db.fd == -1 || current_db.recsize <= 0 || dest == NULL) {
        return -1;
    }

    bytes_read = read(current_db.fd, dest, (size_t)current_db.recsize);
    if (bytes_read == -1 || bytes_read != (ssize_t)current_db.recsize) {
        return -1;
    }

    return 0;
}

/* Записывает одну запись src поверх данных в текущей позиции.
 * src должен указывать на буфер размером не менее recsize байт.
 * Возвращает 0 при полной записи и -1 при неверных аргументах,
 * ошибке write или записи меньшего числа байт, чем размер записи.
 */
int dbwrite(void *src)
{
    ssize_t bytes_written;

    if (current_db.fd == -1 || current_db.recsize <= 0 || src == NULL) {
        return -1;
    }

    bytes_written = write(current_db.fd, src, (size_t)current_db.recsize);
    if (bytes_written == -1 || bytes_written != (ssize_t)current_db.recsize) {
        return -1;
    }

    return 0;
}

/* Добавляет src как новую запись в конец файла.
 * src должен указывать на буфер размером не менее recsize байт.
 * Возвращает 0 при полной записи и -1 при неверных аргументах,
 * ошибке lseek/write или неполной записи.
 */
int dbappend(void *src)
{
    ssize_t bytes_written;

    if (current_db.fd == -1 || current_db.recsize <= 0 || src == NULL) {
        return -1;
    }

    if (lseek(current_db.fd, 0, SEEK_END) == (off_t)-1) {
        return -1;
    }

    bytes_written = write(current_db.fd, src, (size_t)current_db.recsize);
    if (bytes_written == -1 || bytes_written != (ssize_t)current_db.recsize) {
        return -1;
    }

    return 0;
}

/* Удаляет запись, начало которой совпадает с текущей позицией файла.
 * Сдвигает последующие записи на recsize байт влево, усекает файл
 * и оставляет указатель на позиции удаленной записи (либо в новом конце).
 * Возвращает 0 при успехе и -1 при неверном состоянии или ошибке
 * lseek/read/write/ftruncate; короткие чтения и записи считаются ошибкой.
 */
int dbdelete(void)
{
    off_t delete_position;
    off_t file_size;
    off_t source_position;
    off_t destination_position;
    off_t new_size;
    char *buffer;
    ssize_t bytes_read;
    ssize_t bytes_written;

    if (current_db.fd == -1 || current_db.recsize <= 0) {
        return -1;
    }

    delete_position = lseek(current_db.fd, 0, SEEK_CUR);
    if (delete_position == (off_t)-1) {
        return -1;
    }

    file_size = lseek(current_db.fd, 0, SEEK_END);
    if (file_size == (off_t)-1) {
        if (lseek(current_db.fd, delete_position, SEEK_SET) == (off_t)-1) {
            return -1;
        }
        return -1;
    }

    if (lseek(current_db.fd, delete_position, SEEK_SET) == (off_t)-1) {
        return -1;
    }

    if (delete_position >= file_size ||
        delete_position % (off_t)current_db.recsize != 0 ||
        file_size % (off_t)current_db.recsize != 0) {
        return -1;
    }

    buffer = malloc((size_t)current_db.recsize);
    if (buffer == NULL) {
        return -1;
    }

    destination_position = delete_position;
    source_position = delete_position + (off_t)current_db.recsize;

    while (source_position < file_size) {
        if (lseek(current_db.fd, source_position, SEEK_SET) == (off_t)-1) {
            free(buffer);
            if (lseek(current_db.fd, delete_position, SEEK_SET) == (off_t)-1) {
                return -1;
            }
            return -1;
        }

        bytes_read = read(current_db.fd, buffer, (size_t)current_db.recsize);
        if (bytes_read == -1 || bytes_read != (ssize_t)current_db.recsize) {
            free(buffer);
            if (lseek(current_db.fd, delete_position, SEEK_SET) == (off_t)-1) {
                return -1;
            }
            return -1;
        }

        if (lseek(current_db.fd, destination_position, SEEK_SET) == (off_t)-1) {
            free(buffer);
            if (lseek(current_db.fd, delete_position, SEEK_SET) == (off_t)-1) {
                return -1;
            }
            return -1;
        }

        bytes_written = write(current_db.fd, buffer, (size_t)current_db.recsize);
        if (bytes_written == -1 ||
            bytes_written != (ssize_t)current_db.recsize) {
            free(buffer);
            if (lseek(current_db.fd, delete_position, SEEK_SET) == (off_t)-1) {
                return -1;
            }
            return -1;
        }

        source_position += (off_t)current_db.recsize;
        destination_position += (off_t)current_db.recsize;
    }

    new_size = file_size - (off_t)current_db.recsize;
    if (ftruncate(current_db.fd, new_size) == -1) {
        free(buffer);
        if (lseek(current_db.fd, delete_position, SEEK_SET) == (off_t)-1) {
            return -1;
        }
        return -1;
    }

    free(buffer);
    if (lseek(current_db.fd, delete_position, SEEK_SET) == (off_t)-1) {
        return -1;
    }

    return 0;
}
