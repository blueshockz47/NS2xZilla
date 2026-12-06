CC ?= cc
export ASAN_OPTIONS ?= detect_leaks=0
SRC := ../../switch2/third_party/usbdirect
CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter -fno-pie -no-pie -fsanitize=address,undefined -I../../switch2/include -DNS2USB_BUFFER_MIB=4 -DNS2USB_RX_MIB=8 -DNS2USB_COALESCE_MIB=8
SOURCES := $(addprefix $(SRC)/,mtp.c objdb.c dataset.c status.c upload_pipeline.c) host_transport.c host_main.c
.PHONY: test
build/host_mtp: $(SOURCES) $(wildcard $(SRC)/*.h)
	mkdir -p build
	$(CC) $(CFLAGS) $(SOURCES) -lpthread -o $@
test: build/host_mtp
	python3 mtp_test.py build/host_mtp 512
	python3 mtp_test.py build/host_mtp 1024
	python3 test_cancel_retry.py build/host_mtp 1024
	python3 test_gate.py build/host_mtp 1024
	python3 test_eject.py build/host_mtp 512
	python3 test_eject.py build/host_mtp 1024
	$(CC) $(CFLAGS) -I$(SRC) eta_status_test.c $(SRC)/status.c -lpthread -o build/eta_status
	build/eta_status
