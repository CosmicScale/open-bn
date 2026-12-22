/*
 * Log priorities of the OpenMG core and the logger it writes to.
 */
#ifndef TC_LOG_H
#define TC_LOG_H

typedef enum {
	TC_LOG_EMERG = 0,
	TC_LOG_ALERT = 1,
	TC_LOG_CRIT = 2,
	TC_LOG_ERR = 3,
	TC_LOG_WARNING = 4,
	TC_LOG_NOTICE = 5,
	TC_LOG_INFO = 6,
	TC_LOG_DEBUG = 7
} tc_log_priority_t;

/* The format every failing function of the core logs its result and the line it failed at with. */
#define TC_RESULT_LOG_FORMAT "%s() tc_result_t = [%d] line = [%d]"
/* The same for the functions that return a tc_bool_t. */
#define TC_BOOL_LOG_FORMAT "%s() tc_bool_t = [%d] line = [%d]"

/* Writes a message to the encrypted log (write_log.c). */
void write_log(tc_log_priority_t priority, const char *format, ...) __attribute__((format(printf, 2, 3)));

#endif /* TC_LOG_H */
