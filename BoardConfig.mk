# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The DiamaneOS Project

DEVICE_PATH := device/fairphone/FP6

TARGET_ARCH := arm64
TARGET_ARCH_VARIANT := armv8-a-branchprot
TARGET_CPU_ABI := arm64-v8a
TARGET_CPU_VARIANT := generic
# Code ART compiles on the phone (apps at install and update, odrefresh after
# an ART update) targets the cores: Cortex-A520 and A720 have LSE atomics,
# FP16 and dot product and need no Cortex-A53 erratum workarounds. ART gives
# cortex-a55 and cortex-a76 the same features. Pixel 9, whose cores include
# A720 and A520, uses cortex-a55. Native code and the images built here stay
# generic.
TARGET_CPU_VARIANT_RUNTIME := cortex-a55
TARGET_BOARD_PLATFORM := volcano
TARGET_BOOTLOADER_BOARD_NAME := fps
# Keep the authenticated device bootloader. This product builds Android images.
TARGET_NO_BOOTLOADER := true
DEVICE_MANIFEST_FILE := $(DEVICE_PATH)/manifest.xml
DEVICE_MANIFEST_FILE += $(DEVICE_PATH)/camera/fpcamera/fpcamera_algoservice.xml
DEVICE_MANIFEST_FILE += $(DEVICE_PATH)/camera/fpcamera/fpcamera_postproc.xml
DEVICE_FRAMEWORK_COMPATIBILITY_MATRIX_FILE := $(DEVICE_PATH)/framework_compatibility_matrix.xml

TARGET_COPY_OUT_VENDOR := vendor
TARGET_COPY_OUT_ODM := odm
TARGET_COPY_OUT_PRODUCT := product
TARGET_COPY_OUT_SYSTEM_EXT := system_ext
TARGET_COPY_OUT_VENDOR_DLKM := vendor_dlkm
TARGET_COPY_OUT_SYSTEM_DLKM := system_dlkm

# These are device partition capacities, not workstation paths or output sizes.
BOARD_BOOTIMAGE_PARTITION_SIZE := 100663296
BOARD_VENDOR_BOOTIMAGE_PARTITION_SIZE := 100663296
BOARD_INIT_BOOT_IMAGE_PARTITION_SIZE := 8388608
BOARD_RECOVERYIMAGE_PARTITION_SIZE := 104857600
BOARD_DTBOIMG_PARTITION_SIZE := 31457280
BOARD_PVMFWIMAGE_PARTITION_SIZE := 1048576
BOARD_SUPER_PARTITION_SIZE := 9663676416
BOARD_SUPER_PARTITION_GROUPS := diamaneos_dynamic_partitions
BOARD_DIAMANEOS_DYNAMIC_PARTITIONS_SIZE := 9659482112
BOARD_DIAMANEOS_DYNAMIC_PARTITIONS_PARTITION_LIST := system system_ext product vendor odm vendor_dlkm system_dlkm

TARGET_USERIMAGES_USE_EXT4 := true
TARGET_USERIMAGES_USE_F2FS := true
BOARD_SYSTEMIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_SYSTEM_EXTIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_PRODUCTIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_VENDORIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_ODMIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_VENDOR_DLKMIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_SYSTEM_DLKMIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_USES_VENDOR_DLKMIMAGE := true
BOARD_USES_SYSTEM_DLKMIMAGE := true
BOARD_USES_METADATA_PARTITION := true

BOARD_BOOT_HEADER_VERSION := 4
BOARD_INIT_BOOT_HEADER_VERSION := 4
BOARD_USES_GENERIC_KERNEL_IMAGE := true
BOARD_KERNEL_PAGESIZE := 4096
BOARD_RAMDISK_USE_LZ4 := true
# Stock boot v4 carries the kernel. init_boot and recovery carry ramdisks only.
BOARD_EXCLUDE_KERNEL_FROM_RECOVERY_IMAGE := true
# Recovery is a complete A/B partition image, not an imgdiff patch from boot.
BOARD_USES_FULL_RECOVERY_IMAGE := true
BOARD_KERNEL_BASE := 0x00000000
BOARD_MKBOOTIMG_ARGS += --header_version 4 --kernel_offset 0x00008000
BOARD_MKBOOTIMG_ARGS += --ramdisk_offset 0x01000000 --tags_offset 0x00000100
BOARD_MKBOOTIMG_ARGS += --dtb_offset 0x01f00000
BOARD_MKBOOTIMG_INIT_ARGS += --header_version 4
# GKI v4 loaders obtain versions from AVB. Stock uses zero in these headers.
# These trailing arguments override the platform's legacy header defaults.
BOARD_MKBOOTIMG_ARGS += --os_version 0 --os_patch_level 0
BOARD_MKBOOTIMG_INIT_ARGS += --os_version 0 --os_patch_level 0
# Keep recovery and Android on the same mount and encryption definitions.
TARGET_RECOVERY_FSTAB := $(DEVICE_PATH)/boot/fstab.qcom
TARGET_RECOVERY_PIXEL_FORMAT := RGBX_8888
TARGET_RECOVERY_UI_SCREEN_WIDTH := 1080
TARGET_RECOVERY_UI_MARGIN_HEIGHT := 75
TARGET_RECOVERY_UI_BRIGHTNESS_FILE := /sys/class/backlight/panel0-backlight/brightness
TARGET_RECOVERY_UI_MAX_BRIGHTNESS_FILE := /sys/class/backlight/panel0-backlight/max_brightness

# Device-specific fstab, HAL manifests and policy are reviewed with the selected
# vendor closure. Kernel offsets, DT packing and module load lists belong to
# the generated kernel integration. Neither include is optional.
include vendor/fairphone/FP6/BoardConfigVendor.mk
include device/fairphone/FP6-kernel/BoardConfigKernel.mk

# USB-C port control: user builds start with USB data and alt modes off in the
# kernel, as GrapheneOS starts Pixels with the port off, until the port setting
# applies. Normal boot and charger mode load vendor_dlkm with this file.
# Recovery and fastbootd load their own modules without it.
ifeq ($(TARGET_BUILD_VARIANT),user)
BOARD_VENDOR_KERNEL_MODULES_OPTIONS_FILE := $(DEVICE_PATH)/boot/modules/modules.options
endif

# Reviewed source policy belongs to the device tree, not generated stock files.
BOARD_VENDOR_SEPOLICY_DIRS += $(addprefix $(DEVICE_PATH)/sepolicy/,vendor-common vendor-attributes qva-common vendor-volcano qva-volcano)
# Device-owned grants for the FP6 services, reviewed per denial.
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/fp6
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/audio
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/camera
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/telephony
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/gnss
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/nfc
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/bluetooth
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/modem
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/timekeep
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/firmware
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/rkpnames
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/media
SYSTEM_EXT_PUBLIC_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/system-ext-public
SYSTEM_EXT_PRIVATE_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/system-ext-private
# Fairphone Camera (camera/fpcamera): the app's domain and the algorithm service.
SYSTEM_EXT_PUBLIC_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/fpcamera-system-ext-public
SYSTEM_EXT_PRIVATE_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/fpcamera-system-ext-private
BOARD_VENDOR_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/fpcamera-vendor
SYSTEM_EXT_PUBLIC_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/telephony-system-ext-public
SYSTEM_EXT_PRIVATE_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/telephony-system-ext
PRODUCT_PUBLIC_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/product-public
PRODUCT_PRIVATE_SEPOLICY_DIRS += $(DEVICE_PATH)/sepolicy/product-private

# Vendor users of the remote-processor services (tqftpserv, pd-mapper).
TARGET_FS_CONFIG_GEN += $(DEVICE_PATH)/modem/config.fs
# Vendor user of the power stats HAL.
TARGET_FS_CONFIG_GEN += $(DEVICE_PATH)/power/config.fs
# Vendor user of fwrelease. boot/ueventd.rc gives it the firmware partitions.
TARGET_FS_CONFIG_GEN += $(DEVICE_PATH)/firmware/config.fs
# Vendor user of rkpnames.
TARGET_FS_CONFIG_GEN += $(DEVICE_PATH)/rkpnames/config.fs
# Fairphone Camera's algorithm service user (camera/fpcamera/config.fs).
TARGET_FS_CONFIG_GEN += $(DEVICE_PATH)/camera/fpcamera/config.fs
# Vendor user of the boot control HAL. boot/ueventd.rc gives it its nodes.
TARGET_FS_CONFIG_GEN += hardware/qcom/bootctrl/aidl/config.fs
# The filesystem VM's fsvmd services, one user each (vendor/diamaneos fsvm/config.fs and fsvmd.rc).
TARGET_FS_CONFIG_GEN += vendor/diamaneos/fsvm/config.fs

# Isolated source IMS data broker, its dedicated vendor UID and VINTF contract.
include hardware/diamaneos/ims/ims-board.mk

# The open data daemon (hardware/diamaneos/datad) in place of the stock nicmd and its libraries.
# The project tools make the vendor tree without the stock nicm files, and the product refuses a
# tree that has them.
include hardware/diamaneos/datad/android/datad-board.mk
include hardware/diamaneos/ims/wlan-board.mk
include packages/apps/ImsServiceEntitlement/diamaneos/board.mk

# AVB is enabled. Release signing replaces the test identities.
BOARD_AVB_ENABLE := true
BOARD_AVB_KEY_PATH := external/avb/test/data/testkey_rsa4096.pem
BOARD_AVB_ALGORITHM := SHA256_RSA4096
# The top-level vbmeta covers vendor, odm, the dlkm images, dtbo and
# vendor_boot. It uses location 0, as on Pixels. Stock stores 0 there, so a
# return to stock needs `fastboot oem reset-rollback` before relocking.
BOARD_AVB_ROLLBACK_INDEX := $(PLATFORM_SECURITY_PATCH_TIMESTAMP)

# Chains as on stock, at the top rollback index locations (the bootloader keeps
# 32). Stock uses 1 to 4 for its chains.
# The kernel follows the selected vendor source baseline. The generic ramdisk
# follows the platform. Header zeros must not erase their AVB version metadata.
BOOT_SECURITY_PATCH := $(VENDOR_SECURITY_PATCH)
INIT_BOOT_SECURITY_PATCH := $(PLATFORM_SECURITY_PATCH)
BOARD_AVB_RECOVERY_KEY_PATH := $(BOARD_AVB_KEY_PATH)
BOARD_AVB_RECOVERY_ALGORITHM := $(BOARD_AVB_ALGORITHM)
BOARD_AVB_RECOVERY_ROLLBACK_INDEX := $(PLATFORM_SECURITY_PATCH_TIMESTAMP)
BOARD_AVB_RECOVERY_ROLLBACK_INDEX_LOCATION := 28
BOARD_AVB_BOOT_KEY_PATH := $(BOARD_AVB_KEY_PATH)
BOARD_AVB_BOOT_ALGORITHM := $(BOARD_AVB_ALGORITHM)
BOARD_AVB_BOOT_ROLLBACK_INDEX := $(PLATFORM_SECURITY_PATCH_TIMESTAMP)
BOARD_AVB_BOOT_ROLLBACK_INDEX_LOCATION := 30
BOARD_AVB_INIT_BOOT_KEY_PATH := $(BOARD_AVB_KEY_PATH)
BOARD_AVB_INIT_BOOT_ALGORITHM := $(BOARD_AVB_ALGORITHM)
BOARD_AVB_INIT_BOOT_ROLLBACK_INDEX := $(PLATFORM_SECURITY_PATCH_TIMESTAMP)
BOARD_AVB_INIT_BOOT_ROLLBACK_INDEX_LOCATION := 31

# Match the fstab's system-side AVB chain. Generated vendor inputs must not
# redefine its location.
# The FP6 bootloader requests pvmfw whenever its partition exists and rejects a
# verified slot that does not describe it, so the chain must include pvmfw.
BOARD_AVB_VBMETA_SYSTEM := system system_ext product pvmfw
BOARD_AVB_VBMETA_SYSTEM_KEY_PATH := $(BOARD_AVB_KEY_PATH)
BOARD_AVB_VBMETA_SYSTEM_ALGORITHM := $(BOARD_AVB_ALGORITHM)
BOARD_AVB_VBMETA_SYSTEM_ROLLBACK_INDEX := $(PLATFORM_SECURITY_PATCH_TIMESTAMP)
BOARD_AVB_VBMETA_SYSTEM_ROLLBACK_INDEX_LOCATION := 29

# dm-verity hash trees use SHA-256, as on stock. avbtool still defaults to
# SHA-1 for backwards compatibility.
BOARD_AVB_SYSTEM_ADD_HASHTREE_FOOTER_ARGS += --hash_algorithm sha256
BOARD_AVB_SYSTEM_EXT_ADD_HASHTREE_FOOTER_ARGS += --hash_algorithm sha256
BOARD_AVB_PRODUCT_ADD_HASHTREE_FOOTER_ARGS += --hash_algorithm sha256
BOARD_AVB_VENDOR_ADD_HASHTREE_FOOTER_ARGS += --hash_algorithm sha256
BOARD_AVB_ODM_ADD_HASHTREE_FOOTER_ARGS += --hash_algorithm sha256
BOARD_AVB_VENDOR_DLKM_ADD_HASHTREE_FOOTER_ARGS += --hash_algorithm sha256
BOARD_AVB_SYSTEM_DLKM_ADD_HASHTREE_FOOTER_ARGS += --hash_algorithm sha256

# The FP6 bootloader appends androidboot.fstab_suffix itself, and the kernel
# rejects the whole bootconfig when a key is defined twice. Provide only the
# hardware name. fstab lookup falls back from the bootloader's suffix to
# fstab.qcom.
BOARD_BOOTCONFIG += androidboot.hardware=qcom

# First stage init loads its modules in parallel, in the order their
# dependencies allow.
BOARD_BOOTCONFIG += androidboot.load_modules_parallel=true

# No loop device is ever partition-scanned. The vendor device tree passes
# loop.max_part=7, so the kernel read a partition table from every file
# attached to a loop device. Nothing on the FP6 needs loop partitions.
# This comes later on the command line and wins.
BOARD_KERNEL_CMDLINE += loop.max_part=0

# The kernel refuses a protected VM's memory that would take all VMs past
# these counts, before the hypervisor sees it, so vold can wait with a
# notice instead. The hypervisor of firmware 17.48.0 (the code of 17.43.0)
# held 9958 pieces and 1677 stage-2 L3 tables with 12 VMs running, then
# refused the next VM. The kernel's defaults (10000 and 1800) were measured
# on 16.115.0. Measure again with every new firmware.
BOARD_KERNEL_CMDLINE += gunyah_rsc_mgr.vm_pieces_max=9500 \
    gunyah_rsc_mgr.vm_l3_max=1600

# Announce Gunyah to Android's virtualization framework, with the framework
# itself (device.mk), in every build. The FP6 hypervisor runs protected VMs
# only and refuses ordinary ones, so vm.supported stays 0.
BOARD_BOOTCONFIG += androidboot.hypervisor.version=gunyah-fp6 \
    androidboot.hypervisor.vm.supported=0 \
    androidboot.hypervisor.protected_vm.supported=1

# The published FP6 recovery extension uses UFS BSG, not the legacy SG ABI.
SOONG_CONFIG_NAMESPACES += ufsbsg
SOONG_CONFIG_ufsbsg += ufsframework
SOONG_CONFIG_ufsbsg_ufsframework := bsg

# Protect the source-built Qualcomm boot-control service and GPT/UFS helpers.
CFI_INCLUDE_PATHS += hardware/qcom/bootctrl vendor/qcom/opensource/recovery-ext
# And the source-built GNSS HAL, which parses the framework's and the modem's
# location messages. Qualcomm's own builds of these have CFI too.
CFI_INCLUDE_PATHS += hardware/qcom/gps vendor/qcom/opensource/location \
    vendor/qcom/opensource/qmi-framework vendor/qcom/opensource/core-utils/fwk-detect

# Audio: the AudioReach primary HAL, PAL and AGM are built from Fairphone's
# published FP6 sources (audio/audio.mk). Their Android.mk files read these
# flags. The HAL links PAL directly and registers only the AGM HIDL service,
# which libagmclient (PAL and the ALSA plugins) uses inside the HAL process.
# Off: the PAL HIDL service (no client), dynamic logging (closed library) and
# the generic effect framework (its closed library is not shipped).
TARGET_USES_QCOM_MM_AUDIO := true
AUDIO_FEATURE_ENABLED_PAL_HIDL := false
AUDIO_FEATURE_ENABLED_AGM_HIDL := true
AUDIO_FEATURE_ENABLED_DYNAMIC_LOG := false
AUDIO_FEATURE_ENABLED_GEF_SUPPORT := false
# The Android.mk modules set CFI themselves. audioadsprpcd and the AGM HIDL
# interface library are Soong-built (stock has CFI in both).
CFI_INCLUDE_PATHS += \
    vendor/qcom/opensource/audio-hal/primary-hal/adsprpcd \
    vendor/qcom/opensource/agm/ipc/HwBinders/interfaces

# Wi-Fi (QCA6750, qcacld-3.0). The HAL writes ON/OFF to the driver's /dev/wlan
# node and waits for the driver to finish probing before bringing up wlan0.
BOARD_WLAN_DEVICE := qcwcn
BOARD_WPA_SUPPLICANT_PRIVATE_LIB := lib_driver_cmd_qcwcn
WIFI_DRIVER_STATE_CTRL_PARAM := "/dev/wlan"
WIFI_DRIVER_STATE_ON := "ON"
WIFI_DRIVER_STATE_OFF := "OFF"
# The QCA6750 driver reports its interface combinations and the Wi-Fi service
# reloads them into a single combination mode after first configuration. Start
# in that same mode (the legacy STA/AP default modes cannot be re-selected).
WIFI_HAL_INTERFACE_COMBINATIONS := {{{STA}, 1}, {{AP}, 1}, {{P2P, NAN}, 1}}
# Hotspot: AOSP's hostapd (external/wpa_supplicant_8) for nl80211, with
# 802.11ax like stock's. Supplicant driver commands use the Qualcomm backend
# selected above; hostapd uses the standard nl80211 implementation.
BOARD_HOSTAPD_DRIVER := NL80211
WIFI_FEATURE_HOSTAPD_11AX := true
