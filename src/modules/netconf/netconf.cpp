/*
 * The netconf module (/opt0/bn/modules/netconf.so): the Small natives "netConf*", which read, write, back up and
 * test the network settings on a thread of the module.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <syslog.h>
#include <netdb.h>
#include <pthread.h>
#include <semaphore.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <net/if.h>
#include <linux/ps2/mcio.h>
#include <iostream.h>
#include <string>
#include "amx.h"
#include "app/systemparam.h"
#include "ui/navimenu.h"
#include "fs/bbfile.h"
#include "http/httpfile.h"
#include "lib/resuid.h"
#include "script/script_abort_entry.h"
#include "modules/netconf/netconf_file.h"

/* The items of netConfGetValue, netConfSetValue, netConfGetString and netConfSetString. */
enum {
	NETCONF_DEVICE = 0, /* set only: selects the network adaptor */
	NETCONF_DHCP = 1,
	NETCONF_PPPOE = 2,
	NETCONF_AUTO_DNS = 3,
	NETCONF_IP_ADDRESS = 4,
	NETCONF_NETMASK = 5,
	NETCONF_GATEWAY = 6,
	NETCONF_DNS1 = 7,
	NETCONF_DNS2 = 8,
	NETCONF_USER_ID = 9,
	NETCONF_PASSWORD = 10
};

/* Results of the operations besides 0 and -1 (any other failure), as netConfSync returns them. */
enum {
	NETCONF_NOT_CONNECTED = -2,  /* the network cannot be brought up, or it is down */
	NETCONF_BAD_SETTINGS = -3,   /* the file of the settings is not valid */
	NETCONF_HOST_NOT_FOUND = -4, /* the name of the server of the test is not found */
	NETCONF_UNREACHABLE = -5,
	NETCONF_REFUSED = -6,
	NETCONF_TIMED_OUT = -7,
	NETCONF_CARD_FULL = -8,
	NETCONF_UNFORMATTED = -9,    /* the memory card is not formatted, and formatting was not asked for */
	NETCONF_NO_CARD = -10,       /* no PS2 memory card in the port */
	NETCONF_BACKUP_EXISTS = -11, /* the memory card holds a backup, and overwriting it was not asked for */
	NETCONF_NO_SERVER = -12,     /* the address of the server of the test cannot be read */
	NETCONF_NOT_FOUND = -13,     /* there are no settings to copy */
	NETCONF_CANCELED = -14       /* stopped by netConfCancel */
};

/*
 * The programs the operations run: ps2netcfg sets the network up and down, ps2cpnc manages the saved settings (-l, -w)
 * and encrypts (-E) or decrypts (-D) a copy of them.
 */
static const char *_str_cpnc = "/opt0/bn/netconf/ps2cpnc";
static const char *_str_netcfg = "/opt0/bn/netconf/ps2netcfg";
static const char *_str_default = "default"; /* the configuration name given to ps2netcfg */
static const char *_str_cnfname = "netcnf000.dat"; /* the file of the settings */
static const char *_str_mcname = "BWBNNETCNF";     /* the directory of the backup on a memory card */
/* The directories of /var/ps2/network: the settings in use, and the encrypted copy for a memory card. */
static const char *_str_devname[2] = { "hdd", "mc" };

/* The settings being edited by the natives. */
static NET_CONFIG netconf;
/* The host of the system update server, read from the BNUPDATE file: the server of the connection test. */
static string update_url;
static int cnf_count; /* the number of saved settings, 0 or 1 */

/* The thread of the module, which runs one operation (cmd_func) at a time. */
static pthread_t cmd_tid;
static sem_t cmd_sem;          /* posted for each operation */
static int (*cmd_func)(int);   /* the operation that runs, 0 when idle */
static int cmd_alive;          /* the thread loops while it is set */
static volatile int cmd_dead;  /* the thread did not start or stopped at its start: no operation runs */
static int cmd_cancel;         /* set by netConfCancel: no operation is started any more */
static int cmd_rslt;           /* the result of the last operation */
static volatile int cmd_size;  /* the bytes the operation copies in all, 0 when it does not count them */
static volatile int cmd_pos;   /* the bytes copied so far */
static volatile pid_t cmd_pid; /* the process of the program that runs, 0 when none */
static volatile int cmd_kill;  /* the program that runs may be killed by netConfCancel */
static int cmd_arg;            /* the argument of cmd_func */
static int cmd_slot;           /* the memory card port of netConfBackup and netConfRestore */
static int cmd_fmt;            /* set by netConfBackup: an unformatted card may be formatted */
static int cmd_force;          /* set by netConfBackup: a backup on the card may be overwritten */
static uid_t cmd_ruid, cmd_euid, cmd_suid; /* the user ids of the module, given back when the thread ends */

/* The size of the copy buffer of the file helpers. */
#define COPY_BUFFER_SIZE 1024

/*
 * Runs the program path and waits for it; returns its exit status, 127 if it cannot be run or cannot be waited for,
 * 128 + the signal if a signal ended it.
 */
static int _execute(const char *path, char **argv)
{
	int status;
	pid_t pid;

	pid = fork();
	if (pid == 0) {
		execv(path, argv);
		_exit(127);
	}
	if (pid < 0)
		return 127;
	cmd_pid = pid;
	while (waitpid(pid, &status, 0) < 0) {
		if (errno != EINTR) {
			cmd_pid = 0;
			return 127;
		}
	}
	cmd_pid = 0;
	if (WIFSIGNALED(status))
		return 128 + WTERMSIG(status);
	return WEXITSTATUS(status);
}

/* Runs ps2netcfg with the arguments, a NULL-terminated list. */
static int _call_netcfg(const char *arg, ...)
{
	va_list ap;
	char *argv[16];
	int i;

	i = 0;
	argv[i++] = (char *)_str_netcfg;
	argv[i] = (char *)arg;
	va_start(ap, arg);
	while (argv[i++] != NULL)
		argv[i] = va_arg(ap, char *);
	va_end(ap);
	return _execute(_str_netcfg, argv);
}

/* Runs ps2cpnc with the arguments, a NULL-terminated list. */
static int _call_cpnc(const char *arg, ...)
{
	va_list ap;
	char *argv[16];
	int i;

	i = 0;
	argv[i++] = (char *)_str_cpnc;
	argv[i] = (char *)arg;
	va_start(ap, arg);
	while (argv[i++] != NULL)
		argv[i] = va_arg(ap, char *);
	va_end(ap);
	return _execute(_str_cpnc, argv);
}

/* Returns the path of the file name in the settings directory of dev ("hdd" or "mc"), in a static buffer. */
static char *_make_path(const char *dev, const char *name)
{
	static char path[256];

	sprintf(path, "/var/ps2/network/%s/%s", dev, name);
	return path;
}

/* Renames dir/from to dir/to. */
static int _file_rename(const char *dir, const char *from, const char *to)
{
	char oldpath[1024];
	char newpath[8192];

	sprintf(oldpath, "%s/%s", dir, from);
	sprintf(newpath, "%s/%s", dir, to);
	return BBrenameCPP(oldpath, newpath);
}

/* Copies src/name to dst/name, counting the bytes in cmd_pos; returns 0, or the error of an open, read or write. */
static int _file_copy(const char *dst, const char *src, const char *name)
{
	char buf[COPY_BUFFER_SIZE];
	int in, out, n;

	sprintf(buf, "%s/%s", src, name);
	in = BBopenCPP(buf, O_RDONLY);
	if (in >= 0) {
		sprintf(buf, "%s/%s", dst, name);
		out = BBopenCPP(buf, O_WRONLY | O_CREAT | O_TRUNC, 0664);
		if (out >= 0) {
			memset(buf, 0, sizeof(buf));
			while ((n = BBreadCPP(in, buf, sizeof(buf))) > 0) {
				if ((n = BBwriteCPP(out, buf, n)) < 0) {
					cout << "cannot write file [" << n << "]" << endl;
					break;
				}
				cmd_pos += n;
			}
			BBcloseCPP(out);
		} else {
			n = out;
		}
		BBcloseCPP(in);
	} else {
		n = in;
	}
	return n;
}

/* As _file_copy, but the copy in dst is named "_" followed by name, to be renamed once complete. */
static int _file_copy_temp(const char *dst, const char *src, const char *name)
{
	char buf[COPY_BUFFER_SIZE];
	int in, out, n;

	sprintf(buf, "%s/%s", src, name);
	in = BBopenCPP(buf, O_RDONLY);
	if (in >= 0) {
		sprintf(buf, "%s/_%s", dst, name);
		out = BBopenCPP(buf, O_WRONLY | O_CREAT | O_TRUNC, 0664);
		if (out >= 0) {
			memset(buf, 0, sizeof(buf));
			while ((n = BBreadCPP(in, buf, sizeof(buf))) > 0) {
				if ((n = BBwriteCPP(out, buf, n)) < 0) {
					cout << "cannot write file [" << n << "]" << endl;
					break;
				}
				cmd_pos += n;
			}
			BBcloseCPP(out);
		} else {
			n = out;
		}
		BBcloseCPP(in);
	} else {
		n = in;
	}
	return n;
}

/* Creates the file path, or empties it. */
static int _file_touch(const char *path)
{
	int fd;

	fd = BBopenCPP(path, O_WRONLY | O_CREAT | O_TRUNC, 0664);
	if (fd >= 0)
		BBcloseCPP(fd);
	return fd;
}

/* Returns 1 if path exists, 0 otherwise. */
static int _file_exist(const char *path)
{
	struct stat st;

	return lstat(path, &st) == 0;
}

/* Returns the size of the file path, -1 if it does not exist. */
static int _file_size(const char *path)
{
	struct stat st;

	if (BBlstatCPP(path, &st) < 0)
		return -1;
	return st.st_size;
}

/* Returns the bytes _file_mkdir copies (the icon files of a memory card directory), or the error of _file_size. */
static int _file_mkdir_size()
{
	int size, ret;

	size = 0;
	if ((ret = _file_size("linux:/opt0/bn/netconf/icon.sys")) < 0)
		return ret;
	size += ret;
	if ((ret = _file_size("linux:/opt0/bn/netconf/bnsettings.ico")) < 0)
		return ret;
	size += ret;
	return size;
}

/* Memory card file attribute: the file or save cannot be copied. */
#define MC_ATTR_DUP_PROHIBIT 0x0008

/*
 * Fills the backup directory dir on a memory card: protects it from copying, adds an empty file name and the icon
 * files. icon.sys is copied as "_icon.sys", for the caller to rename once the settings are in place.
 */
static int _file_fill(const char *dir, const char *name)
{
	char path[256];
	unsigned short attr;
	int ret;

	sprintf(path, "%s/%s", dir, name);
	if ((ret = BBgetMCattrCPP(dir, &attr)) < 0)
		return ret;
	if ((ret = BBsetMCattrCPP(dir, attr | MC_ATTR_DUP_PROHIBIT)) < 0)
		return ret;
	if ((ret = _file_touch(path)) < 0)
		return ret;
	if ((ret = _file_copy(dir, "linux:/opt0/bn/netconf", "bnsettings.ico")) < 0)
		return ret;
	return _file_copy_temp(dir, "linux:/opt0/bn/netconf", "icon.sys");
}

/* Creates the backup directory dir on a memory card and fills it (_file_fill). */
static int _file_mkdir(const char *dir, const char *name)
{
	int ret;

	if ((ret = BBmkdirCPP(dir, 0777)) < 0)
		return ret;
	return _file_fill(dir, name);
}

/* Returns 1 if the backup directory dir holds its icon, as icon.sys or as the "_icon.sys" of a backup in progress. */
static int _mc_has_icon(const char *dir)
{
	char path[256];
	struct stat st;

	sprintf(path, "%s/icon.sys", dir);
	if (BBlstatCPP(path, &st) == 0)
		return 1;
	sprintf(path, "%s/_icon.sys", dir);
	return BBlstatCPP(path, &st) == 0;
}

/*
 * Starts func(arg) on the thread of the module; returns -1 while another operation runs, after a cancel, or when the
 * thread cannot run operations (netConfSync then gives -1).
 */
static int _send_command(int (*func)(int), int arg)
{
	if (cmd_func != 0 || cmd_cancel != 0 || cmd_dead != 0)
		return -1;
	cmd_func = func;
	cmd_arg = arg;
	cmd_pos = cmd_size = 0;
	cmd_kill = 0;
	sem_post(&cmd_sem);
	return 0;
}

/* Returns the index of key in the table of n keys, -1 if it is not there. */
static int _find_id(const char *key, const char **tbl, int n)
{
	int i;

	for (i = 0; i < n; i++) {
		if (strcmp(key, tbl[i]) == 0)
			return i;
	}
	return -1;
}

/*
 * Parses the lines "key=value" of buf: for each key of the table of n keys, calls its function on the value. Stops
 * at the first function that fails, and returns its result.
 */
static int _parse_main(char *buf, const char **tbl, int (**func)(const char *), int n)
{
	char *line;
	char *key;
	int id, ret;

	while ((line = strsep(&buf, "\r\n")) != NULL) {
		key = strsep(&line, "=");
		if (key == NULL || line == NULL)
			continue;
		id = _find_id(key, tbl, n);
		if (id < 0)
			continue;
		ret = func[id](line);
		if (ret < 0)
			return ret;
	}
	return 0;
}

/* URL=: keeps the host of the URL in update_url. */
static int _func_bnupdate_url(const char *value)
{
	sceHTTPParsedURI *uri;
	int ret;

	uri = sceHTTPParseURI(value, 96);
	ret = 0;
	if (uri != NULL) {
		update_url = uri->host;
		sceHTTPFreeURI(uri);
	} else {
		ret = SCE_HTTP_ERR_NOMEM;
	}
	return ret;
}

/* Parses the contents of the BNUPDATE file. */
static int _parse_bnupdate(char *buf)
{
	static const char *tbl[] = { "URL" };
	static int (*func[])(const char *) = { _func_bnupdate_url };

	return _parse_main(buf, tbl, func, 1);
}

/* Reads the BNUPDATE file path, decodes it with Script__Abort and parses it. */
static int _read_bnupdate(const char *path)
{
	struct stat st;
	int fd, ret, size;
	char *buf;

	if (BBlstatCPP(path, &st) >= 0 && (fd = BBopenCPP(path, O_RDONLY)) >= 0) {
		buf = (char *)malloc(st.st_size + 1);
		if (buf != NULL) {
			size = BBreadCPP(fd, buf, st.st_size);
			if (size == st.st_size) {
				ret = Script__Abort(size, buf, &size);
				if (ret >= 0) {
					buf[size] = '\0';
					ret = _parse_bnupdate(buf);
				}
			} else {
				ret = SCE_HTTP_ERR_IO;
			}
			free(buf);
		} else {
			ret = SCE_HTTP_ERR_NOMEM;
		}
		BBcloseCPP(fd);
	} else {
		ret = SCE_HTTP_ERR_IO;
	}
	return ret;
}

/* Cleanup handler of _connect_test: closes the socket. */
static void _close_socket(void *arg)
{
	close((int)arg);
}

/* Connects to addr; returns 0 or a NETCONF_* result. */
static int _connect_test(sockaddr_in *addr)
{
	int s, rslt;

	s = socket(AF_INET, SOCK_STREAM, 0);
	if (s >= 0) {
		pthread_cleanup_push(_close_socket, (void *)s);
		if (connect(s, (sockaddr *)addr, sizeof(*addr)) < 0) {
			switch (errno) {
			case ECONNREFUSED:
				rslt = NETCONF_REFUSED;
				break;
			case ETIMEDOUT:
				rslt = NETCONF_TIMED_OUT;
				break;
			case ENETUNREACH:
				rslt = NETCONF_UNREACHABLE;
				break;
			default:
				rslt = -1;
				break;
			}
		} else {
			rslt = 0;
		}
		pthread_cleanup_pop(1);
	} else {
		rslt = -1;
	}
	syslog(LOG_INFO, "test result = %d\n", rslt);
	return rslt;
}

/* Reads the address of the interface ifname into addr; returns 0, or NETCONF_NOT_CONNECTED if it has none. */
static int _get_ifaddr(const char *ifname, unsigned int *addr)
{
	struct ifreq ifr;
	int s, rslt;

	rslt = NETCONF_NOT_CONNECTED;
	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s >= 0) {
		strcpy(ifr.ifr_name, ifname);
		ifr.ifr_addr.sa_family = AF_INET;
		if (ioctl(s, SIOCGIFADDR, &ifr) >= 0) {
			rslt = 0;
			*addr = ((sockaddr_in *)&ifr.ifr_addr)->sin_addr.s_addr;
		}
		close(s);
	}
	return rslt;
}

/* Reads the first two name servers of /etc/resolv.conf into dns; returns how many were read. */
static int _read_resolv(unsigned int *dns)
{
	FILE *fp;
	char line[256];
	char *p, *q;
	int n;

	n = 0;
	fp = fopen("/etc/resolv.conf", "r");
	if (fp != NULL) {
		while (fgets(line, sizeof(line), fp) != NULL) {
			p = line;
			q = strsep(&p, "\r\n");
			if (q == NULL)
				continue;
			p = strsep(&q, " \t");
			if (p == NULL)
				continue;
			if (strcmp(p, "nameserver") != 0)
				continue;
			/* NOTE: bug: a "nameserver" line without an address leaves q NULL, which is dereferenced */
			while (isspace(*q))
				q++;
			*dns++ = _getIP2I(q);
			if (++n >= 2)
				break;
		}
		fclose(fp);
	}
	return n;
}

/* Cleanup handler of the thread: ends the operation that runs as canceled, runs ps2netcfg -t, restores the user ids. */
static void _thread_cleanup(void *)
{
	if (cmd_func != 0) {
		cmd_rslt = NETCONF_CANCELED;
		cmd_func = 0;
	}
	cmd_kill = 0;
	_call_netcfg("-t", NULL);
	setresuid(cmd_ruid, cmd_euid, cmd_suid);
}

/*
 * The thread cannot run operations: refuses the next ones. An operation accepted before is left in cmd_func, where
 * netConfSync and netConfCancel ignore it, so that one accepted at the same time cannot stay busy.
 */
static void *_thread_failed()
{
	cmd_rslt = -1;
	cmd_dead = 1;
	return NULL;
}

/*
 * The thread of the module: switches to root, runs ps2netcfg -i, then runs the operations of _send_command until Exit.
 * It may be canceled only where an operation enables it.
 */
static void *_thread_main(void *)
{
	int oldstate;
	int ret;

	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &oldstate);
	ret = getresuid(&cmd_ruid, &cmd_euid, &cmd_suid);
	if (ret == 0)
		ret = setresuid(0, 0, 0);
	if (ret < 0)
		return _thread_failed();
	if (_call_netcfg("-i", NULL) != 0) {
		setresuid(cmd_ruid, cmd_euid, cmd_suid);
		return _thread_failed();
	}
	pthread_cleanup_push(_thread_cleanup, NULL);
	nice(15);
	while (cmd_alive) {
		sem_wait(&cmd_sem);
		if (cmd_func != 0) {
			cmd_rslt = cmd_func(cmd_arg);
			cmd_func = 0;
		}
	}
	pthread_cleanup_pop(1);
	return NULL;
}

/*
 * Entry points that bn resolves by name after dlopen (app/module.cpp): start and stop the thread of the module. Init
 * also disables the navigation menu.
 */
extern "C" void Init()
{
	NaviMenu::Enable(false);
	sem_init(&cmd_sem, 0, 0);
	cmd_alive = 1;
	cmd_func = 0;
	cmd_cancel = 0;
	cmd_dead = 0;
	if (pthread_create(&cmd_tid, NULL, _thread_main, NULL) != 0)
		_thread_failed();
}

extern "C" void Exit()
{
	cmd_alive = 0;
	sem_post(&cmd_sem);
	pthread_join(cmd_tid, NULL);
}

/* Runs ps2cpnc -l, then counts the saved settings: 1 if the file of the settings exists, 0 otherwise. */
static int _netConfInit_async(int)
{
	if (_call_cpnc("-l", NULL) == 0) {
		cnf_count = _file_exist(_make_path(_str_devname[0], _str_cnfname)) != 0;
		return 0;
	}
	return -1;
}

/* netConfInit() */
static cell AMX_NATIVE_CALL _netConfInit(AMX *amx, cell *params)
{
	return _send_command(_netConfInit_async, 0);
}

/*
 * netConfCancel(): cancels the thread of the module, which stops the operation only where it enables cancellation
 * (netConfDefault, netConfTest), and kills the program it runs if it may be killed. No operation starts after it.
 */
static cell AMX_NATIVE_CALL _netConfCancel(AMX *amx, cell *params)
{
	int busy = cmd_func != 0 && cmd_dead == 0;

	if (busy) {
		/*
		 * Read once, before the cancel: the thread clears cmd_pid when the program ends (kill(0) would signal bn
		 * itself), and once canceled it runs ps2netcfg -t, which must not be killed.
		 */
		pid_t pid = cmd_kill != 0 ? cmd_pid : 0;

		cmd_cancel = 1;
		pthread_cancel(cmd_tid);
		if (pid > 0)
			kill(pid, SIGTERM);
	}
	return busy;
}

/* netConfSync(&progress) */
static cell AMX_NATIVE_CALL _netConfSync(AMX *amx, cell *params)
{
	cell *progress;
	int busy = cmd_func != 0 && cmd_dead == 0;

	if (amx_GetAddr(amx, params[1], &progress) != AMX_ERR_NONE)
		return busy;
	if (busy) {
		*progress = cmd_size != 0 ? cmd_pos * 100 / cmd_size : 0;
	} else {
		*progress = cmd_rslt;
	}
	return busy;
}

/* netConfGetCount(): the number of saved settings. */
static cell AMX_NATIVE_CALL _netConfGetCount(AMX *amx, cell *params)
{
	return cnf_count;
}

/* netConfGetDesc(index, buf[]): writes nothing. */
static cell AMX_NATIVE_CALL _netConfGetDesc(AMX *amx, cell *params)
{
	return 0;
}

/* netConfGetDevCount(): the network adaptor is the one device. */
static cell AMX_NATIVE_CALL _netConfGetDevCount(AMX *amx, cell *params)
{
	return 1;
}

/* netConfGetDevDesc(index, buf[]): the name of the network adaptor, as a packed string. */
static cell AMX_NATIVE_CALL _netConfGetDevDesc(AMX *amx, cell *params)
{
	cell *buf;

	if (amx_GetAddr(amx, params[2], &buf) != AMX_ERR_NONE)
		return -1;
	amx_SetString(buf, "SCE/Ethernet (Network Adaptor)", 1);
	return 0;
}

/* Reads the saved settings into netconf, or empties it when index is negative. */
static int _netConfOpen_async(int index)
{
	FILE *fp;
	int rslt;

	netconf_init(&netconf);
	if (index < 0)
		return 0;
	fp = fopen(_make_path(_str_devname[0], _str_cnfname), "r");
	rslt = -1;
	if (fp != NULL) {
		rslt = netconf_read(&netconf, fp) < 0 ? NETCONF_BAD_SETTINGS : 0;
		fclose(fp);
	}
	return rslt;
}

/* netConfOpen(index) */
static cell AMX_NATIVE_CALL _netConfOpen(AMX *amx, cell *params)
{
	return _send_command(_netConfOpen_async, params[1]);
}

/* Writes netconf as the settings, runs ps2cpnc -w on them and counts the saved settings again. */
static int _netConfClose_async(int)
{
	FILE *fp;
	int rslt;

	fp = fopen(_make_path(_str_devname[0], _str_cnfname), "w");
	rslt = -1;
	if (fp != NULL) {
		rslt = netconf_write(&netconf, fp);
		fclose(fp);
	}
	if (rslt != 0)
		return -1;
	if (_call_cpnc("-w", _str_cnfname, NULL) == 0) {
		cnf_count = _file_exist(_make_path(_str_devname[0], _str_cnfname)) != 0;
		return 0;
	}
	return -1;
}

/* netConfClose() */
static cell AMX_NATIVE_CALL _netConfClose(AMX *amx, cell *params)
{
	return _send_command(_netConfClose_async, 0);
}

/*
 * Takes the network down (ps2netcfg -d), then brings it up with the saved settings (-r, -c). Only the connection may
 * be canceled, and then ps2netcfg may be killed.
 */
static int _netConfDefault_async(int)
{
	int oldstate;
	int rslt;

	SystemParam::network_up = 0;
	_call_netcfg("-d", _str_default, NULL);
	if (_call_netcfg("-r", _str_cnfname, NULL) != 0)
		return -1;
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &oldstate);
	pthread_testcancel();
	cmd_kill = 1;
	rslt = _call_netcfg("-c", _str_default, NULL);
	cmd_kill = 0;
	if (rslt != 0)
		pthread_testcancel();
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &oldstate);
	if (rslt != 0)
		return NETCONF_NOT_CONNECTED;
	SystemParam::network_up = 1;
	return 0;
}

/* netConfDefault(index) */
static cell AMX_NATIVE_CALL _netConfDefault(AMX *amx, cell *params)
{
	return _send_command(_netConfDefault_async, params[1]);
}

/* The free space, in blocks of 1 KB, that a backup needs on the memory card. */
#define MC_BACKUP_FREE 40

/*
 * Checks the memory card in port cmd_slot: it must be a PS2 memory card, formatted unless cmd_fmt allows formatting
 * it, and, when check_free is set and it is formatted, with room for a backup. formatted, if not NULL, receives
 * whether it is formatted.
 */
static int __check_memoca(int *formatted, bool check_free)
{
	int type, free_blocks, format;

	/* 0: the same card as at the last query; -1, -2: another card, formatted or not */
	if (BBgetMCInfoCPP(cmd_slot, 0, &type, &free_blocks, &format) < -2)
		return NETCONF_NO_CARD;
	if (type != PS2MC_TYPE_PS2)
		return NETCONF_NO_CARD;
	if (format != 0) {
		if (check_free && free_blocks < MC_BACKUP_FREE)
			return NETCONF_CARD_FULL;
	} else {
		if (BBgetMCInfoCPP(cmd_slot, 0, &type, &free_blocks, &format) != 0)
			return -1;
		if (cmd_fmt == 0)
			return NETCONF_UNFORMATTED;
	}
	if (formatted != NULL)
		*formatted = format;
	return 0;
}

/*
 * Copies the settings to the memory card in port cmd_slot, into the directory _str_mcname with its icon. icon.sys is
 * renamed away while the copy runs, so that an interrupted copy leaves no valid save.
 */
static int _netConfBackup_async(int)
{
	char path[256];
	struct stat st;
	int format;
	int rslt;

	/* overwriting a backup needs no free space: only the icon files of a new or incomplete directory do */
	sprintf(path, "mc%1d0:/%s", cmd_slot, _str_mcname);
	rslt = __check_memoca(&format, !_mc_has_icon(path));
	if (rslt < 0)
		return rslt;
	sprintf(path, "mc%1d0:/%s/icon.sys", cmd_slot, _str_mcname);
	if (BBlstatCPP(path, &st) == 0 && cmd_force == 0)
		return NETCONF_BACKUP_EXISTS;
	if (format == 0 && cmd_fmt != 0) {
		if (BBMCFormatCPP(cmd_slot, 0) < 0)
			return -1;
	}
	sprintf(path, "/var/ps2/network/%s", _str_devname[1]);
	if (lstat(path, &st) < 0) {
		if (system("mkdir -p /var/ps2/network/mc 1>/dev/null 2>/dev/null") != 0)
			return -1;
	}
	if (_call_cpnc("-E", "/var/ps2/network/hdd/netcnf000.dat", "/var/ps2/network/mc/netcnf000.dat", NULL) != 0)
		return NETCONF_NOT_FOUND;
	rslt = _file_size("linux:/var/ps2/network/mc/netcnf000.dat");
	if (rslt < 0)
		return -1;
	cmd_size = rslt;
	sprintf(path, "mc%1d0:/%s", cmd_slot, _str_mcname);
	if (BBlstatCPP(path, &st) < 0) {
		rslt = _file_mkdir_size();
		if (rslt < 0)
			return -1;
		cmd_size += rslt;
		if (_file_mkdir(path, _str_mcname) != 0)
			return -1;
	} else if (_file_rename(path, "icon.sys", "_icon.sys") < 0 && !_mc_has_icon(path)) {
		/* a backup interrupted while it made the directory left it without its icon: fill it again */
		rslt = _file_mkdir_size();
		if (rslt < 0)
			return -1;
		cmd_size += rslt;
		if (_file_fill(path, _str_mcname) != 0)
			return -1;
	}
	if (_file_copy(path, "linux:/var/ps2/network/mc", _str_cnfname) != 0)
		return -1;
	if (_file_rename(path, "_icon.sys", "icon.sys") < 0)
		return -1;
	return 0;
}

/* netConfBackup(index, port, overwrite, format) */
static cell AMX_NATIVE_CALL _netConfBackup(AMX *amx, cell *params)
{
	cmd_slot = params[2];
	cmd_force = params[3];
	cmd_fmt = params[4];
	return _send_command(_netConfBackup_async, params[1]);
}

/* Copies the settings back from the memory card in port cmd_slot, checks them and makes them the saved ones. */
static int _netConfRestore_async(int)
{
	char path[256];
	struct stat st;
	char file[256];
	int rslt, size;

	/* NOTE: bug: cmd_fmt is the one of the last netConfBackup, so an unformatted card can pass the check */
	rslt = __check_memoca(NULL, false);
	if (rslt < 0)
		return rslt;
	sprintf(path, "/var/ps2/network/%s", _str_devname[1]);
	if (lstat(path, &st) < 0) {
		if (system("mkdir -p /var/ps2/network/mc 1>/dev/null 2>/dev/null") != 0)
			return -1;
	}
	sprintf(path, "mc%1d0:/%s", cmd_slot, _str_mcname);
	sprintf(file, "%s/%s", path, _str_cnfname);
	size = _file_size(file);
	if (size < 0)
		return NETCONF_NOT_FOUND;
	cmd_size = size;
	if (_file_copy("linux:/var/ps2/network/mc", path, _str_cnfname) != 0)
		return -1;
	if (_call_cpnc("-D", "/var/ps2/network/mc/netcnf000.dat", "/var/ps2/network/hdd/temp.dat", NULL) != 0)
		return -1;
	if (netconf_check("/var/ps2/network/hdd/temp.dat") < 0) {
		remove("/var/ps2/network/hdd/temp.dat");
		return NETCONF_BAD_SETTINGS;
	}
	if (rename("/var/ps2/network/hdd/temp.dat", "/var/ps2/network/hdd/netcnf000.dat") != 0)
		return -1;
	if (_call_cpnc("-w", _str_cnfname, NULL) != 0)
		return -1;
	cnf_count = _file_exist(_make_path(_str_devname[0], _str_cnfname)) != 0;
	return 0;
}

/* netConfRestore(index, port) */
static cell AMX_NATIVE_CALL _netConfRestore(AMX *amx, cell *params)
{
	cmd_slot = params[2];
	return _send_command(_netConfRestore_async, params[1]);
}

/*
 * Returns a nibble per memory card port, port 0 in the high one: the card type, and 4 if the card is formatted; 0
 * without a card.
 */
static int _netConfDetect_async(int)
{
	int type, free_blocks, format;
	int port, rslt;

	rslt = 0;
	for (port = 0; port < 2; port++) {
		rslt <<= 4;
		if (BBgetMCInfoCPP(port, 0, &type, &free_blocks, &format) >= -2)
			rslt |= type | format << 2;
	}
	return rslt;
}

/* netConfDetect() */
static cell AMX_NATIVE_CALL _netConfDetect(AMX *amx, cell *params)
{
	return _send_command(_netConfDetect_async, 0);
}

/* Times gethostbyname_r is retried while the name server answers TRY_AGAIN, three seconds apart. */
#define TEST_LOOKUP_RETRIES 4
/* Times the connection is tried. */
#define TEST_CONNECT_TRIES 3

/* Looks up the server of the system update and connects to its http port; both steps may be canceled. */
static int _netConfTest_async(int)
{
	struct hostent hostbuf;
	char buf[2048];
	sockaddr_in addr;
	int oldstate;
	struct hostent *host;
	int rslt;
	int retry, tries;
	struct servent *serv;

	rslt = _read_bnupdate("/opt0/bn/sysconf/BNUPDATE");
	if (rslt < 0)
		return NETCONF_NO_SERVER;
	pthread_setcancelstate(PTHREAD_CANCEL_ENABLE, &oldstate);
	retry = 0;
lookup:
	if (gethostbyname_r(update_url.c_str(), &hostbuf, buf, sizeof(buf), &host, &rslt) != 0 || host == NULL) {
		/* rslt holds the h_errno of the lookup; a lookup that finds nothing may also return 0 with no host */
		if (rslt == HOST_NOT_FOUND) {
			rslt = NETCONF_HOST_NOT_FOUND;
			goto done;
		}
		if (rslt == TRY_AGAIN && retry++ < TEST_LOOKUP_RETRIES) {
			sleep(3);
			goto lookup;
		}
		rslt = -1;
		goto done;
	}
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = *(unsigned int *)host->h_addr_list[0];
	serv = getservbyname("http", "tcp");
	if (serv != NULL)
		addr.sin_port = htons(ntohs(serv->s_port)); /* redundant as written */
	else
		addr.sin_port = htons(80);
	for (tries = TEST_CONNECT_TRIES; tries != 0; tries--) {
		rslt = _connect_test(&addr);
		if (rslt == 0)
			break;
	}
done:
	pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &oldstate);
	return rslt;
}

/* netConfTest(index) */
static cell AMX_NATIVE_CALL _netConfTest(AMX *amx, cell *params)
{
	return _send_command(_netConfTest_async, params[1]);
}

/* Reads the address and the name servers of the connection that is up (ppp0, else eth0) into netconf. */
static int _netConfGetInfo_async(int)
{
	int rslt;

	rslt = NETCONF_NOT_CONNECTED;
	if (SystemParam::network_up) {
		rslt = _get_ifaddr("ppp0", &netconf.address);
		if (rslt < 0) {
			rslt = _get_ifaddr("eth0", &netconf.address);
			if (rslt < 0)
				netconf.address = 0;
		}
		memset(netconf.nameserver, 0, sizeof(netconf.nameserver));
		_read_resolv(netconf.nameserver);
	}
	return rslt;
}

/* netConfGetInfo() */
static cell AMX_NATIVE_CALL _netConfGetInfo(AMX *amx, cell *params)
{
	return _send_command(_netConfGetInfo_async, 0);
}

/* netConfGetValue(item) */
static cell AMX_NATIVE_CALL _netConfGetValue(AMX *amx, cell *params)
{
	switch (params[1]) {
	case NETCONF_DHCP:
		return netconf.dhcp;
	case NETCONF_PPPOE:
		return netconf.pppoe;
	case NETCONF_AUTO_DNS:
		return netconf.dns_nego;
	case NETCONF_IP_ADDRESS:
		return netconf.address;
	case NETCONF_NETMASK:
		return netconf.netmask;
	case NETCONF_GATEWAY:
		return netconf.gateway;
	case NETCONF_DNS1:
		return netconf.nameserver[0];
	case NETCONF_DNS2:
		return netconf.nameserver[1];
	}
	return -1;
}

/* netConfSetValue(item, value): the flags take 0 or 1, a PPPoE connection is of type ppp. */
static cell AMX_NATIVE_CALL _netConfSetValue(AMX *amx, cell *params)
{
	switch (params[1]) {
	case NETCONF_DEVICE:
		netconf.dev_type = NETCNF_TYPE_NIC;
		netconf.vendor = "SCE";
		netconf.product = "Ethernet (Network Adaptor)";
		break;
	case NETCONF_DHCP:
		netconf.dhcp = params[2] != 0;
		break;
	case NETCONF_PPPOE:
		netconf.pppoe = params[2] != 0;
		netconf.ifc_type = netconf.pppoe ? NETCNF_TYPE_PPP : netconf.dev_type;
		break;
	case NETCONF_AUTO_DNS:
		netconf.dns_nego = params[2] != 0;
		break;
	case NETCONF_IP_ADDRESS:
		netconf.address = params[2];
		break;
	case NETCONF_NETMASK:
		netconf.netmask = params[2];
		break;
	case NETCONF_GATEWAY:
		netconf.gateway = params[2];
		break;
	case NETCONF_DNS1:
		netconf.nameserver[0] = params[2];
		break;
	case NETCONF_DNS2:
		netconf.nameserver[1] = params[2];
		break;
	default:
		return -1;
	}
	return 0;
}

/* netConfGetString(item, buf[], maxlength) */
static cell AMX_NATIVE_CALL _netConfGetString(AMX *amx, cell *params)
{
	cell *buf;

	amx_GetAddr(amx, params[2], &buf);
	/* NOTE: bug: maxlength is ignored, the whole value is written */
	switch (params[1]) {
	case NETCONF_USER_ID:
		amx_SetString(buf, (char *)netconf.auth_name.c_str(), 1);
		break;
	case NETCONF_PASSWORD:
		amx_SetString(buf, (char *)netconf.auth_key.c_str(), 1);
		break;
	default:
		return -1;
	}
	return 0;
}

/* netConfSetString(item, value[]) */
static cell AMX_NATIVE_CALL _netConfSetString(AMX *amx, cell *params)
{
	cell *value;
	char str[256];

	amx_GetAddr(amx, params[2], &value);
	amx_GetString(str, value); /* NOTE: bug: no limit, a string of 256 characters or more overflows the buffer */
	switch (params[1]) {
	case NETCONF_USER_ID:
		netconf.auth_name = str;
		break;
	case NETCONF_PASSWORD:
		netconf.auth_key = str;
		break;
	default:
		return -1;
	}
	return 0;
}

AMX_NATIVE_INFO FuncTable[] = {
	{ "netConfInit", _netConfInit },
	{ "netConfCancel", _netConfCancel },
	{ "netConfSync", _netConfSync },
	{ "netConfTest", _netConfTest },
	{ "netConfDetect", _netConfDetect },
	{ "netConfOpen", _netConfOpen },
	{ "netConfClose", _netConfClose },
	{ "netConfDefault", _netConfDefault },
	{ "netConfBackup", _netConfBackup },
	{ "netConfRestore", _netConfRestore },
	{ "netConfGetInfo", _netConfGetInfo },
	{ "netConfGetCount", _netConfGetCount },
	{ "netConfGetDesc", _netConfGetDesc },
	{ "netConfGetDevCount", _netConfGetDevCount },
	{ "netConfGetDevDesc", _netConfGetDevDesc },
	{ "netConfGetValue", _netConfGetValue },
	{ "netConfSetValue", _netConfSetValue },
	{ "netConfGetString", _netConfGetString },
	{ "netConfSetString", _netConfSetString },
	{ 0, 0 },
};
