# bootloader/Makefile
all : flash

RV003USB:=../rv003usb
TARGET:=bootloader
CH32FUN:=$(RV003USB)/ch32fun/ch32fun
TARGET_MCU:=CH32V003

ADDITIONAL_C_FILES+=$(RV003USB)/rv003usb/rv003usb.S
SYSTEM_C:=
EXTRA_CFLAGS:=-I. -I$(RV003USB)/lib -DUSE_TINY_BOOT -I$(RV003USB)/rv003usb

LINKER_SCRIPT:=$(RV003USB)/bootloader/ch32v003fun-usb-bootloader.ld
WRITE_SECTION:=bootloader
FLASH_COMMAND:=$(CH32FUN)/../minichlink/minichlink -a -w $(TARGET).bin $(WRITE_SECTION) -B

include $(CH32FUN)/ch32fun.mk

flash : cv_flash
clean : cv_clean
