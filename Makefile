# make                 -> build ./prodcon
# make SYS_PC_BASE=464 -> if your first syscall number is not 473
SYS_PC_BASE ?= 473

prodcon: prodcon_user.c
	gcc -Wall -o prodcon prodcon_user.c -pthread -DSYS_PC_BASE=$(SYS_PC_BASE)

clean:
	rm -f prodcon
