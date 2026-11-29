/*
 * pvctl - konsola operatora (klient procesu P8 admin)
 *
 * Polecenia wysyła do kolejki MQ_CMD, odpowiedzi odbiera z własnej
 * kolejki /pv_reply_<pid>.
 *
 *   pvfarm> login admin      (hasło bez echa - getpass)
 *   pvfarm> status
 */
#include <fcntl.h>
#include <mqueue.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "pv.h"

int main(void)
{
    mqd_t cmdq = mq_open(MQ_CMD, O_WRONLY);
    if (cmdq == (mqd_t)-1) { perror("mq_open (czy pvfarm działa?)"); return 1; }

    char reply_name[32];
    snprintf(reply_name, sizeof reply_name, MQ_REPLY_FMT, getpid());
    struct mq_attr attr = { .mq_maxmsg = 2, .mq_msgsize = sizeof(pv_reply_t) };
    mqd_t repq = mq_open(reply_name, O_CREAT | O_RDONLY, 0600, &attr);
    if (repq == (mqd_t)-1) { perror("mq_open reply"); return 1; }

    int tty = isatty(0);
    char line[100];
    while (1) {
        if (tty) { printf("pvfarm> "); fflush(stdout); }
        if (!fgets(line, sizeof line, stdin)) break;
        line[strcspn(line, "\n")] = '\0';
        if (!line[0]) continue;
        if (!strcmp(line, "quit")) break;
        if (!tty) printf("> %s\n", line);

        pv_cmd_t c = { .client = getpid() };
        char user[32];
        if (sscanf(line, "login %31s", user) == 1 && !strchr(line + 6, ' ')) {
            /* hasło: z terminala bez echa, w skrypcie - z następnej linii */
            char pass[64] = "";
            if (tty) snprintf(pass, sizeof pass, "%s", getpass("hasło: "));
            else if (fgets(pass, sizeof pass, stdin)) pass[strcspn(pass, "\n")] = '\0';
            snprintf(c.line, sizeof c.line, "login %s %s", user, pass);
        } else {
            snprintf(c.line, sizeof c.line, "%s", line);
        }

        mq_send(cmdq, (char *)&c, sizeof c, 0);
        pv_reply_t r;
        if (mq_receive(repq, (char *)&r, sizeof r, NULL) > 0)
            printf("%s%s\n", r.ok ? "" : "BŁĄD: ", r.text);
    }

    pv_cmd_t c = { .client = getpid(), .line = "logout" };
    mq_send(cmdq, (char *)&c, sizeof c, 0);
    mq_close(repq);
    mq_unlink(reply_name);
    mq_close(cmdq);
    return 0;
}
