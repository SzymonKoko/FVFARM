# Farma PV - system sterowania (POSIX IPC + OpenSSL)
# Linux / WSL. Wymagane pakiety: gcc make libssl-dev libcrypt-dev

CC     = gcc
CFLAGS = -Wall -Wextra -O2 -D_GNU_SOURCE -Iinclude
LIBS   = -pthread -lrt

SYSTEM = src/supervisor.c src/p1_sensors.c src/p2_grid.c src/p3_inverter.c \
         src/p4_tracker.c src/p5_thermal.c src/p6_energy.c src/p7_alarm.c \
         src/p8_admin.c src/p9_netgw.c src/common.c src/ring.c

all: bin/pvfarm bin/pvsim bin/pvctl bin/race_demo

bin/pvfarm: $(SYSTEM) include/*.h
	mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $(SYSTEM) $(LIBS) -lcrypto -lcrypt

bin/pvsim: tools/pvsim.c src/common.c src/ring.c include/*.h
	mkdir -p bin
	$(CC) $(CFLAGS) -o $@ tools/pvsim.c src/common.c src/ring.c $(LIBS) -lcrypto

bin/pvctl: tools/pvctl.c include/pv.h
	mkdir -p bin
	$(CC) $(CFLAGS) -o $@ tools/pvctl.c $(LIBS)

bin/race_demo: tools/race_demo.c
	mkdir -p bin
	$(CC) $(CFLAGS) -o $@ tools/race_demo.c $(LIBS)

# konto administratora i klucz HMAC - gotowymi narzędziami OpenSSL
setup:
	@read -p "hasło dla admin: " P; echo "admin:$$(openssl passwd -6 "$$P")" > pvfarm.cred
	openssl rand -out pvfarm.key 32
	chmod 600 pvfarm.cred pvfarm.key

clean:
	rm -rf bin

.PHONY: all setup clean
