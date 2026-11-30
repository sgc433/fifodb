#ifndef BASE_H
#define BASE_H

/* Состояние текущей базы данных. */
struct dbinfo {
    char name;
    int fd;
    int recsize;
};

int dbuse(char *fname, int recsize);
void dbclose(void);
int dbgoto(int number);
int dbreccount(void);
int dbread(void *dest);
int dbwrite(void *src);
int dbappend(void *src);
int dbdelete(void);

#endif
