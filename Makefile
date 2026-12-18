ARCH := x86_64
IMAGE := cruxos.iso
KERNEL := build/kernel
USER_ELF := build/user_hello
LINUX_HELLO := build/linux_hello
CC ?= gcc
HOST_CC ?= cc

CFLAGS := -g -O2 -pipe -Wall -Wextra -std=gnu11 -ffreestanding -fno-stack-protector \
	-fno-stack-check -fno-lto -fno-PIE -fno-PIC -m64 -march=x86-64 -mno-80387 \
	-mno-mmx -mno-sse -mno-sse2 -mno-red-zone -mcmodel=kernel -MMD -MP \
	-I kernel/include

LDFLAGS := -m64 -nostdlib -static -no-pie \
	-Wl,-z,max-page-size=0x1000 \
	-Wl,-T,kernel/linker-scripts/$(ARCH).lds

SRCS := $(filter-out kernel/src/vfs.c,$(shell find kernel/src -name '*.c')) build/vfs_big.c
ASMS := $(shell find kernel/src -name '*.S')
OBJS := $(patsubst kernel/src/%.c, build/obj/%.c.o, $(SRCS)) $(patsubst kernel/src/%.S, build/obj/%.S.o, $(ASMS))

LIMINE_TARBALL := limine-binary.tar.gz
LIMINE_DIR := limine-binary
BUSYBOX_URL := https://busybox.net/downloads/binaries/1.35.0-x86_64-linux-musl/busybox
BUSYBOX_BIN := build/busybox

.PHONY: all clean distclean run run-bios

all: $(IMAGE)

build/vfs_big.c: kernel/src/vfs.c
	mkdir -p build
	sed -e 's/#define VFS_MAX_FILE 4096/#define VFS_MAX_FILE (256 * 1024)/' \
	    -e 's/#define VFS_MAX_TOTAL (64 \* 1024)/#define VFS_MAX_TOTAL (512 * 1024)/' $< > $@

$(KERNEL): $(OBJS) kernel/include/font8x8.h kernel/include/user_hello_blob.h kernel/include/linux_hello_blob.h
	mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

build/obj/%.c.o: kernel/src/%.c kernel/include/font8x8.h kernel/include/user_hello_blob.h kernel/include/linux_hello_blob.h kernel/assets/wallpapers_pack.h
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

build/obj/build/%.c.o: build/%.c kernel/include/font8x8.h kernel/include/user_hello_blob.h kernel/include/linux_hello_blob.h kernel/assets/wallpapers_pack.h
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

build/obj/%.S.o: kernel/src/%.S
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIMINE_TARBALL):
	curl -fL -o $@ https://github.com/Limine-Bootloader/Limine/releases/latest/download/limine-binary.tar.gz

$(LIMINE_DIR): $(LIMINE_TARBALL)
	rm -rf $(LIMINE_DIR)
	mkdir -p $(LIMINE_DIR)
	tar -xzf $(LIMINE_TARBALL)
	cd $(LIMINE_DIR) && $(HOST_CC) -g -O2 -pipe -std=c99 -D_FILE_OFFSET_BITS=64 limine.c -o limine

kernel/include/font8x8.h:
	curl -fL -o $@ https://raw.githubusercontent.com/dhepper/font8x8/master/font8x8_basic.h

$(USER_ELF): user/hello.c
	mkdir -p $(@D)
	$(CC) -static -nostdlib -m64 -O2 -fno-pie -no-pie -o $@ $<

kernel/include/user_hello_blob.h: $(USER_ELF)
	python3 tools/gen_blob.py $(USER_ELF) $@

$(LINUX_HELLO): user/linux_hello.c
	mkdir -p $(@D)
	$(CC) -static -nostdlib -m64 -O2 -fno-pie -no-pie -o $@ $<

kernel/include/linux_hello_blob.h: $(LINUX_HELLO)
	python3 tools/gen_blob_linux.py $(LINUX_HELLO) $@

kernel/assets/wallpapers_pack.h: tools/gen_wallpapers.py
	mkdir -p kernel/assets
	python3 tools/gen_wallpapers.py

$(BUSYBOX_BIN):
	mkdir -p $(@D)
	curl -fL -o $@ $(BUSYBOX_URL)
	chmod +x $@

$(IMAGE): $(KERNEL) $(LIMINE_DIR) $(BUSYBOX_BIN)
	rm -rf iso_root
	mkdir -p iso_root/boot/limine iso_root/EFI/BOOT iso_root/bin
	cp $(KERNEL) iso_root/boot/kernel
	cp limine.conf iso_root/boot/limine/
	cp $(LIMINE_DIR)/limine-bios.sys $(LIMINE_DIR)/limine-bios-cd.bin $(LIMINE_DIR)/limine-uefi-cd.bin \
		iso_root/boot/limine/
	cp $(LIMINE_DIR)/BOOTX64.EFI $(LIMINE_DIR)/BOOTIA32.EFI iso_root/EFI/BOOT/
	cp $(BUSYBOX_BIN) iso_root/bin/busybox
	xorriso -as mkisofs -R -r -J \
		-b boot/limine/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		-hfsplus -apm-block-size 2048 \
		--efi-boot boot/limine/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		iso_root -o $(IMAGE)
	./$(LIMINE_DIR)/limine bios-install $(IMAGE)
	rm -rf iso_root

run: $(IMAGE)
	qemu-system-x86_64 -M q35 -cdrom $(IMAGE) -m 256M

run-bios: $(IMAGE)
	qemu-system-x86_64 -M q35 -cdrom $(IMAGE) -m 256M

clean:
	rm -rf build iso_root $(IMAGE) $(OBJS) $(OBJS:.o=.d)

distclean: clean
	rm -rf $(LIMINE_DIR) $(LIMINE_TARBALL)

-include $(OBJS:.o=.d)
