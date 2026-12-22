/*
 * System calls of the QT library.
 */
#ifndef MQT_SYS_H
#define MQT_SYS_H

#include <sys/types.h>

int mqtRead(int fd, char *buf, size_t size);

#endif
