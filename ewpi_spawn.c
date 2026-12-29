#include <string.h>

#ifdef _WIN32
# include <stdio.h>
# include <windows.h>
#else
# include <errno.h>
# include <fcntl.h>
# include <stdio.h>
# include <stdlib.h>
# include <sys/wait.h>
# include <unistd.h>
#endif

#include "ewpi_spawn.h"

#ifdef _WIN32

int ewpi_spawnv(const char *host, const char *prog, const char *arg)
{
    char cmd[1024];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    SECURITY_ATTRIBUTES sa;
    HANDLE null_handle = INVALID_HANDLE_VALUE;
    DWORD exit_code = 1;
    BOOL res = FALSE;
    int written;
    int success = 0;

    if (prog == NULL || *prog == '\0')
        return 0;

    if (arg == NULL)
        arg = "";

    if (host != NULL && *host != '\0')
    {
        written = snprintf(cmd, sizeof(cmd), "%s-%s %s",
                           host, prog, arg);
    }
    else
    {
        written = snprintf(cmd, sizeof(cmd), "%s %s",
                           prog, arg);
    }

    if (written < 0 || (size_t)written >= sizeof(cmd))
        return 0;

    ZeroMemory(&pi, sizeof(pi));
    ZeroMemory(&sa, sizeof(sa));
    sa.nLength = sizeof(SECURITY_ATTRIBUTES);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;
    null_handle = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (null_handle != INVALID_HANDLE_VALUE)
    {
        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = null_handle;
        si.hStdError = null_handle;
        si.hStdOutput = null_handle;

        if (CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0UL, NULL, NULL, &si, &pi))
        {
            CloseHandle(null_handle);
            null_handle = INVALID_HANDLE_VALUE;

            WaitForSingleObject(pi.hProcess, INFINITE);
            res = GetExitCodeProcess(pi.hProcess, &exit_code);
            if (res && exit_code == 0UL)
                success = 1;
            else if (res)
                fprintf(stderr, "ewpi: '%s' exited with code %lu\n",
                        cmd, (unsigned long)exit_code);
            else
                fprintf(stderr, "ewpi: could not read exit code for '%s' (Windows error %lu)\n",
                        cmd, (unsigned long)GetLastError());
        }
        else
        {
            fprintf(stderr, "ewpi: CreateProcess failed for '%s' (Windows error %lu)\n",
                    cmd, (unsigned long)GetLastError());
        }
    }
    if (pi.hProcess != NULL)
        CloseHandle(pi.hProcess);
    if (pi.hThread != NULL)
        CloseHandle(pi.hThread);
    if (null_handle != INVALID_HANDLE_VALUE)
        CloseHandle(null_handle);

    return success;
}

#else

int ewpi_spawnv(const char *host, const char *prog, const char *arg)
{
    pid_t pid;

    if (prog == NULL || *prog == '\0')
        return 0;

    pid = fork();
    if (pid < 0)
        return 0;

    if (pid == 0)
    {
        /* child */
        char cmd[256];
        char *args[3];
        int fd;
        int written;

        fd = open("/dev/null", O_WRONLY);
        if (fd <  0) _exit(1);
        if (dup2(fd, 1) < 0) _exit(1);
        if (dup2(fd, 2) < 0) _exit(1);
        if (close(fd) < 0) _exit(1);

        if (host != NULL && *host != '\0')
            written = snprintf(cmd, sizeof(cmd), "%s-%s", host, prog);
        else
            written = snprintf(cmd, sizeof(cmd), "%s", prog);

        if (written < 0 || (size_t)written >= sizeof(cmd))
            _exit(1);

        args[0] = cmd;
        /* NULL or empty arg means: run with no extra argument. */
        args[1] = (arg != NULL && *arg != '\0') ? (char *)arg : NULL;
        args[2] = NULL;
        execvp(args[0], args);
        _exit(errno);
    }
    else
    {
        /* parent */
        int status;
        int ret;

        ret = waitpid(pid, &status, 0);
        if (ret < 0)
            return 0;

        return WIFEXITED(status) ? (WEXITSTATUS(status) == 0) : 0;
    }
}
#endif

int ewpi_spawn(const char *host, const char *prog, const char *option)
{
    return ewpi_spawnv(host, prog, option);
}

#ifdef _WIN32

static int
_ew_cmd_append(char *dst, size_t cap, size_t *used, const char *bytes, size_t n)
{
    if (*used + n >= cap)
        return 0;
    memcpy(dst + *used, bytes, n);
    *used += n;
    dst[*used] = '\0';
    return 1;
}

/* Command-line quoting rules used by the Microsoft C runtime. */
static int
_ew_cmd_append_arg(char *dst, size_t cap, size_t *used, const char *arg)
{
    size_t i = 0;
    int quote = (*arg == '\0');

    for (i = 0; arg[i] != '\0' && !quote; i++)
    {
        if (arg[i] == ' ' || arg[i] == '\t' || arg[i] == '"')
            quote = 1;
    }

    if (*used != 0 && !_ew_cmd_append(dst, cap, used, " ", 1))
        return 0;
    if (!quote)
        return _ew_cmd_append(dst, cap, used, arg, strlen(arg));
    if (!_ew_cmd_append(dst, cap, used, "\"", 1))
        return 0;

    i = 0;
    while (1)
    {
        unsigned back = 0;

        while (arg[i] == '\\')
        {
            back++;
            i++;
        }
        if (arg[i] == '\0')
        {
            while (back > 0)
            {
                back--;
                if (!_ew_cmd_append(dst, cap, used, "\\\\", 2))
                    return 0;
            }
            break;
        }
        if (arg[i] == '"')
        {
            while (back > 0)
            {
                back--;
                if (!_ew_cmd_append(dst, cap, used, "\\\\", 2))
                    return 0;
            }
            if (!_ew_cmd_append(dst, cap, used, "\\\"", 2))
                return 0;
            i++;
            continue;
        }
        while (back > 0)
        {
            back--;
            if (!_ew_cmd_append(dst, cap, used, "\\", 1))
                return 0;
        }
        if (!_ew_cmd_append(dst, cap, used, &arg[i], 1))
            return 0;
        i++;
    }

    return _ew_cmd_append(dst, cap, used, "\"", 1);
}

#endif

int ewpi_run(const char *cwd, const char *const argv[])
{
    if (argv == NULL || argv[0] == NULL || argv[0][0] == '\0')
        return 0;

#ifdef _WIN32
    char cmd[32768];
    size_t used = 0;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD exit_code = 1;
    int i;

    cmd[0] = '\0';
    for (i = 0; argv[i] != NULL; i++)
    {
        if (!_ew_cmd_append_arg(cmd, sizeof(cmd), &used, argv[i]))
            return 0;
    }

    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi))
        return 0;

    WaitForSingleObject(pi.hProcess, INFINITE);
    if (!GetExitCodeProcess(pi.hProcess, &exit_code))
        exit_code = 1;
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return exit_code == 0;
#else
    pid_t pid = fork();

    if (pid < 0)
        return 0;

    if (pid == 0)
    {
        char *args[64];
        int i;

        if (cwd != NULL && cwd[0] != '\0' && chdir(cwd) != 0)
            _exit(127);
        for (i = 0; argv[i] != NULL; i++)
        {
            if (i >= 63)
                _exit(127);
            args[i] = (char *)argv[i];
        }
        args[i] = NULL;
        execvp(args[0], args);
        _exit(127);
    }

    {
        int status = 0;

        if (waitpid(pid, &status, 0) < 0)
            return 0;
        return WIFEXITED(status) ? (WEXITSTATUS(status) == 0) : 0;
    }
#endif
}
