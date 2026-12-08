# SPDX-License-Identifier: GPL-2.0-or-later
# Host build/test for the KBL recovery pieces.
#
#   make test          run the kblflash interposer test
#   make check-scripts bash -n the recovery init script

CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra

.PHONY: all test check-scripts clean

all: test

test:
	./kblflash/test/run_test.sh

check-scripts:
	bash -n init/kbl-recovery-init.sh

clean:
	rm -f *.so
