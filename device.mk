# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The DiamaneOS Project

PRODUCT_SHIPPING_API_LEVEL := 35
# The FP6 kernel uses 4 KiB pages. Validate every selected
# prebuilt against this size rather than the generic ARM64 16 KiB default.
PRODUCT_MAX_PAGE_SIZE_SUPPORTED := 4096
PRODUCT_CHECK_PREBUILT_MAX_PAGE_SIZE := true
PRODUCT_USE_DYNAMIC_PARTITIONS := true
PRODUCT_BUILD_SUPER_PARTITION := true
PRODUCT_BUILD_RECOVERY_IMAGE := true
# Userdata is formatted through recovery, never packaged from a reference image.
PRODUCT_BUILD_USERDATA_IMAGE := false
# Casefolded shared storage, as stock and Pixels: file names in /sdcard compare
# case-insensitively without a FUSE lookup (project quota is always on for f2fs).
# The feature is fixed when /data is formatted: after any wipe (Settings,
# recovery, bootloader lock/unlock) the next boot's vold formats it and reads
# these properties. Never use fastboot -w on the FP6: the bootloader reports
# ext4 for an encrypted userdata, so the computer would write the wrong
# filesystem. Never ship a build that turns this back off.
$(call inherit-product, $(SRC_TARGET_DIR)/product/emulated_storage.mk)

# Use the maintained transition-surface cleanup in the selected FP6 release.
PRODUCT_RELEASE_CONFIG_MAPS += \
    device/fairphone/FP6/aconfig/release/release_config_map.textproto

$(call inherit-product, $(SRC_TARGET_DIR)/product/virtual_ab_ota/launch_with_vendor_ramdisk.mk)
# Compressed Virtual A/B, as stock and Pixels: OTAs write lz4-compressed
# snapshots that the userspace snapshot daemon merges (the kernel has dm-user
# and io_uring), so an update needs far less free space on /data. The generic
# ramdisk already has the first-stage snapuserd. Recovery, which also runs
# fastbootd, needs its own to finish a pending merge before a wipe or a flash.
# Takes effect from the first OTA whose source build carries these properties.
$(call inherit-product, $(SRC_TARGET_DIR)/product/virtual_ab_ota/vabc_features.mk)
PRODUCT_VIRTUAL_AB_COMPRESSION_METHOD := lz4
PRODUCT_VENDOR_PROPERTIES += ro.virtual_ab.compression.threads=true
PRODUCT_PACKAGES += snapuserd.recovery

# The stock GPU driver and graphics mapper are HIDL HALs. Android only includes
# hwservicemanager by default for devices shipping at API 34 or older, and
# without it HIDL, including passthrough HALs, is unavailable.
PRODUCT_PACKAGES += hwservicemanager

# The display composer (built from source) registers its QService, and the
# stock peripheral manager its service, on /dev/vndbinder. Android only includes
# vndservicemanager for devices shipping at API 29 or older, and this product
# does not inherit base_vendor.mk.
PRODUCT_PACKAGES += vndservicemanager

# OEM unlocking, as stock: Android's persistent data block service manages the
# bootloader's unlock-ability flag, the last byte of the frp partition (edk2
# FastbootCmds.c ReadAllowUnlockValue), and Settings shows the toggle.
PRODUCT_VENDOR_PROPERTIES += \
    ro.frp.pst=/dev/block/bootdevice/by-name/frp \
    ro.oem_unlock_supported=1

# Remote key provisioning, as stock: without a hostname keystore2 treats it as
# off, and stock declares the TEE KeyMint RKP-only (no factory attestation
# key). The hostname only switches it on. The server rkpd talks to is set by
# GrapheneOS's RemoteKeyProvisioningSettings (frameworks/base,
# android.ext.settings, default the GrapheneOS proxy, https://<hostname>/v1
# only if the user picks the standard server). DiamaneOS's backend replaces it
# there (tools endpoint contract rkp-proxy).
PRODUCT_VENDOR_PROPERTIES += \
    remote_provisioning.hostname=remoteprovisioning.googleapis.com \
    remote_provisioning.tee.rkp_only=true

# Keys, as stock: when the metadata key is created after a wipe, vold first asks
# KeyMint to delete every old key, rollback-resistant ones included.
# AndroidKeyStore offers the TEE's 3DES keys.
PRODUCT_VENDOR_PROPERTIES += \
    ro.crypto.metadata_init_delete_all_keys.enabled=true \
    ro.hardware.keystore_desede=true

# Device-ID attestation sends these to KeyMint, which checks them against the
# IDs provisioned at the factory, so they carry stock's values. The visible
# brand stays DiamaneOS. Stock sets brand, name and model. Device and
# manufacturer pin what ro.product.vendor.* reports.
PRODUCT_BRAND_FOR_ATTESTATION := Fairphone
PRODUCT_NAME_FOR_ATTESTATION := FP6
PRODUCT_MODEL_FOR_ATTESTATION := Fairphone 6
PRODUCT_DEVICE_FOR_ATTESTATION := FP6
PRODUCT_MANUFACTURER_FOR_ATTESTATION := Fairphone

# Recovery has no zygote or normal vendor init. Platform recovery imports this.
PRODUCT_COPY_FILES += \
    device/fairphone/FP6/boot/init.recovery.qcom.rc:$(TARGET_COPY_OUT_RECOVERY)/root/init.recovery.qcom.rc

# Keep one UFS fstab for early and late mounting.
PRODUCT_COPY_FILES += \
    device/fairphone/FP6/boot/ueventd.rc:$(TARGET_COPY_OUT_VENDOR)/etc/ueventd.rc \
    device/fairphone/FP6/boot/init.qcom.usb.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/init.qcom.usb.rc \
    device/fairphone/FP6/boot/init.qcom.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/hw/init.qcom.rc \
    device/fairphone/FP6/boot/sensors_list.txt:$(TARGET_COPY_OUT_VENDOR)/etc/sensors/sensors_list.txt \
    device/fairphone/FP6/boot/fstab.qcom:$(TARGET_COPY_OUT_VENDOR)/etc/fstab.qcom \
    device/fairphone/FP6/boot/fstab.qcom:$(TARGET_COPY_OUT_VENDOR_RAMDISK)/first_stage_ramdisk/system/etc/fstab.qcom

# Seals the Moments switch's kernel floor once per boot (system_ext, so it runs
# as init, the policy property is platform-only).
PRODUCT_COPY_FILES += \
    device/fairphone/FP6/boot/init.privacy_switch.rc:$(TARGET_COPY_OUT_SYSTEM_EXT)/etc/init/init.privacy_switch.rc

# The vendor_dlkm load list split into streams that init.qcom.rc loads in
# parallel. Together they must list every module of the kernel's
# modules.load once, each in its order (image verification checks this).
PRODUCT_COPY_FILES += \
    $(foreach s,platform wireless audio data crypto media display touch, \
        device/fairphone/FP6/boot/modules/modules.load.$(s):$(TARGET_COPY_OUT_VENDOR_DLKM)/lib/modules/modules.load.$(s))

# CPU, scheduler, deep sleep and memory tuning with stock's values (the kernel
# defaults pin every core at its maximum clock and keep deep sleep off).
PRODUCT_COPY_FILES += \
    device/fairphone/FP6/boot/init.fp6.perf.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/init.fp6.perf.rc

# Firmware, DSP and Bluetooth mount points from fstab.qcom (see Android.mk).
# Without them the modem partition is never mounted and the ADSP, CDSP and
# modem cannot load their firmware.
PRODUCT_PACKAGES += \
    fp6_vendor_mount_point_firmware_mnt \
    fp6_vendor_mount_point_dsp \
    fp6_vendor_mount_point_bt_firmware

# Source-built hardware services. Boot control owns GPT slot attributes and
# UFS selection in both normal Android and recovery.
PRODUCT_PACKAGES += \
    toolbox_vendor \
    android.hardware.boot-service.qti \
    android.hardware.boot-service.qti.recovery \
    android.hardware.thermal-service.qti \
    vendor.qti.hardware.lights.service \
    vendor.qti.hardware.vibrator.service \
    android.hardware.usb-service.qti \
    android.hardware.usb.gadget-service.qti \
    usb_compositions.conf \
    android.hardware.health-service.qti \
    android.hardware.health-service.qti_recovery

# Standalone vendor modprobe (/vendor/bin/modprobe). Android 17 QPR2 split
# modprobe out of toolbox_vendor into modprobe_vendor, which base_vendor.mk
# normally adds. Without it the vendor.modprobe_* streams in init.qcom.rc
# never start and init hangs in on fs.
PRODUCT_PACKAGES += modprobe_vendor

# The health service's uevent filter (libhealthloop). Without it the service
# wakes for every kernel uevent instead of power-supply events only.
# base_vendor.mk, which this product does not inherit, normally adds it.
PRODUCT_PACKAGES += filterPowerSupplyEvents.o

# Off-mode charging animation. The health service reads the images from
# /vendor only.
PRODUCT_PACKAGES += charger_res_images_vendor

# Qualcomm display stack built from source (hardware/qcom-caf/sm8650/display and
# its interface repositories). The stock Android 14 composer does not present
# under Android 17 without libsdmextension and is untested with it. The source
# build allows patching and hardening the code that handles every app's
# buffers. Configuration values follow the usual setup for Qualcomm 6.1-kernel
# platforms. Stock declares a wide-colour panel.
$(call soong_config_set,qtidisplay,default,true)
$(call soong_config_set,qtidisplay,drmpp,true)
$(call soong_config_set,qtidisplay,gralloc4,true)
$(call soong_config_set,qtidisplay,headless,false)
$(call soong_config_set,qtidisplay,llvmcov,false)
$(call soong_config_set,qtidisplay,llvmsa,false)
$(call soong_config_set,qtidisplay,smmu_proxy,false)
$(call soong_config_set,qtidisplay,ubwcp_headers,false)
$(call soong_config_set,qtidisplay,udfps,false)
$(call soong_config_set,qtidisplay,var1,false)
$(call soong_config_set,qtidisplay,var2,false)
$(call soong_config_set,qtidisplay,var3,false)
$(call soong_config_set,qtidisplay,wide_color,true)
PRODUCT_PACKAGES += \
    android.hardware.graphics.mapper@4.0-impl-qti-display \
    vendor.qti.hardware.display.allocator-service \
    vendor.qti.hardware.display.composer-service \
    vendor.qti.hardware.display.composer-service.rc \
    vendor.qti.hardware.display.composer-service.xml \
    vendor.qti.hardware.display.mapper@4.0.vendor \
    vendor.display.config@2.0.vendor \
    libdisplayconfig.qti \
    libdrmutils \
    libfilefinder \
    libgpu_tonemapper \
    libgralloc.qti \
    libqdMetaData \
    libqdutils \
    libsdedrm \
    libsdmcore \
    libsdmdal \
    libsdmutils

# tinyxml2 with the Android 14 ABI for the stock display color manager (see
# compat/tinyxml2-v34).
PRODUCT_PACKAGES += libtxml2v34

# Source-built Android 17 Wi-Fi services. The pinned kernel loads its QCA6750
# driver. The vendor HAL is Qualcomm's CodeLinaro Wi-Fi HAL (hardware/qcom/wlan
# fork, Soong-converted). The HAL signals driver readiness through /dev/wlan
# (BoardConfig.mk). The stock cnss-daemon is not selected.
PRODUCT_SOONG_NAMESPACES += \
    device/fairphone/FP6/wifi \
    hardware/qcom/wlan/cld80211-lib \
    hardware/qcom/wlan/qcwcn
$(call inherit-product, vendor/diamaneos/config/wifi.mk)
PRODUCT_PACKAGES += \
    libcld80211 \
    fp6_wpa_supplicant_conf \
    fp6_wlan_cfg_ini
# Supplicant overlays, identical to stock. p2p_disabled keeps P2P off wlan0.
# Otherwise the supplicant registers wlan0 as its P2P interface and the
# framework cannot add it as a station.
PRODUCT_COPY_FILES += \
    device/fairphone/FP6/wifi/wpa_supplicant_overlay.conf:$(TARGET_COPY_OUT_VENDOR)/etc/wifi/wpa_supplicant_overlay.conf \
    device/fairphone/FP6/wifi/p2p_supplicant_overlay.conf:$(TARGET_COPY_OUT_VENDOR)/etc/wifi/p2p_supplicant_overlay.conf
# Hotspot, Wi-Fi Direct and Wi-Fi Aware, as GrapheneOS has them on Pixels and
# the stock FP6 declares them. hostapd is AOSP's, with its own init file and
# policy (BoardConfig.mk). The driver creates p2p0 and wifi-aware0. Aware uses
# wifi-aware0, as on stock. The Wi-Fi overlay declares the hotspot and P2P
# capabilities, MAC randomization included (wifi/README.md).
PRODUCT_PACKAGES += hostapd
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.wifi.direct.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.wifi.direct.xml \
    frameworks/native/data/etc/android.hardware.wifi.aware.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.wifi.aware.xml
PRODUCT_VENDOR_PROPERTIES += wifi.aware.interface=wifi-aware0

# Audio: the AudioReach HAL, PAL and AGM from source with AOSP adapters (audio/audio.mk).
$(call inherit-product, device/fairphone/FP6/audio/audio.mk)

# Hardware subsystems. Each subsystem makefile documents its stock and
# source-built parts.
$(call inherit-product, device/fairphone/FP6/power/power.mk)
$(call inherit-product, device/fairphone/FP6/modem/modem.mk)
$(call inherit-product, device/fairphone/FP6/bluetooth/bluetooth.mk)
$(call inherit-product, device/fairphone/FP6/nfc/nfc.mk)
$(call inherit-product, device/fairphone/FP6/gnss/gnss.mk)
# Android's virtualization framework for protected VMs, as on Pixels, in
# every build. BoardConfig.mk sets the hypervisor bootconfig to match. Release
# signing makes pvmfw trust only the release AVB key (the virt APEX payload key).
$(call inherit-product, packages/modules/Virtualization/apex/product_packages.mk)
# The decode service: images other apps hand over are decoded in a protected
# VM (packages/apps/DiamaneOSSanitizer).
PRODUCT_PACKAGES += DiamaneOSSanitizer
$(call inherit-product, device/fairphone/FP6/telephony/telephony.mk)

$(call inherit-product, device/fairphone/FP6/camera/camera.mk)
# Video recording and hardware video codecs (media/media.mk).
$(call inherit-product, device/fairphone/FP6/media/media.mk)

# Phone memory profile and graphics version, matching stock. Without the heap
# properties ART falls back to a 16 MB heap and the framework runs out of memory.
$(call inherit-product, frameworks/native/build/phone-xhdpi-6144-dalvik-heap.mk)
PRODUCT_VENDOR_PROPERTIES += ro.opengles.version=196610

# The SoC maker and model apps read through Build.SOC_MANUFACTURER and
# Build.SOC_MODEL, as stock (which sets the model at boot from the SoC id,
# both FP6 SoC ids are SM7635).
PRODUCT_VENDOR_PROPERTIES += \
    ro.soc.manufacturer=QTI \
    ro.soc.model=SM7635

# Stock's two ANGLE workarounds for this GPU, used where ANGLE renders
# (Vanadium, WebView, per-app ANGLE): linear filtering for YUV video textures
# and pass-through for an unspecified colour space.
PRODUCT_VENDOR_PROPERTIES += \
    debug.angle.feature_overrides_enabled=preferLinearFilterForYUV:mapUnspecifiedColorSpaceToPassThrough

# The FP6 panel is 1116x2484 at 480 dpi on stock Android 16. Without an
# explicit density, Android 17 chooses 213 dpi and renders the UI too small.
# A panel property, so it belongs to the vendor partition.
PRODUCT_VENDOR_PROPERTIES += ro.sf.lcd_density=480

# Framework, Settings and SystemUI hardware configuration (rro/): display
# cutout, corners, status bar, navigation bar, colour modes and their names,
# 120 Hz refresh rate, the Smooth display switch, always-on display, double-tap
# to wake and Tap to check phone (all off by default) and the side fingerprint
# sensor description.
PRODUCT_PACKAGES += \
    FP6FrameworksOverlay \
    FP6SettingsOverlay \
    FP6SystemUIOverlay

# Measured brightness table, manual range and high-brightness limits
# (display/display_port_130.xml, Android.bp).
PRODUCT_PACKAGES += fp6_displayconfig_port130

# Fingerprint: the AIDL service in fingerprint/ drives the stock FocalTech
# module. The module keeps its own SONAME as file name, so it cannot collide
# with AOSP's reference fingerprint modules. hw_get_module finds it through
# ro.hardware.fingerprint=fp6 and the hw/fingerprint.fp6.so link.
PRODUCT_VENDOR_PROPERTIES += ro.hardware.fingerprint=fp6
PRODUCT_PACKAGES += android.hardware.biometrics.fingerprint-service.fp6
# Deletes fingerprint files that an earlier system left on persist.
PRODUCT_PACKAGES += fpclean
# The stock FocalTech module and trusted app are debug builds that log
# auth-token fields, the token HMAC and trusted-app traces at debug level. Keep
# every FocalTech tag at info. (The module's own switch is only read from a
# /data file, which is deliberately not created.)
PRODUCT_VENDOR_PROPERTIES += \
    log.tag.focaltech=I \
    log.tag.focaltech:ca:client=I \
    log.tag.focaltech:config=I \
    log.tag.focaltech:efc=I \
    log.tag.focaltech:file=I \
    log.tag.focaltech:hal:base=I \
    log.tag.focaltech:hal:core=I \
    log.tag.focaltech:hal:device=I \
    log.tag.focaltech:hal:interface=I \
    log.tag.focaltech:hal:logger=I \
    log.tag.focaltech:libfpdata=I \
    log.tag.focaltech:libfpsensor=I \
    log.tag.focaltech:service:stub=I \
    log.tag.focaltech:ta:base=I \
    log.tag.focaltech:ta:core=I \
    log.tag.focaltech:ta:ctx=I \
    log.tag.focaltech:ta:device=I \
    log.tag.focaltech:ta:file=I \
    log.tag.focaltech:ta:interface=I \
    log.tag.focaltech:ta:payment=I \
    log.tag.focaltech:ta:spi=I \
    log.tag.focaltech:util=I \
    log.tag.focaltech:version=I

# Clock across reboots: the PMIC RTC is read-only from Linux, so without help
# every boot starts at the build date. timekeepd (timekeep/) restores the
# clock at post-fs-data, before zygote, from the RTC counter plus the offset it
# saved when the time was last set (and at least hourly). Qualcomm's
# time_daemon and TimeService app stay out.
PRODUCT_PACKAGES += timekeepd

# Settings shows the Fairphone firmware release of the booted slot, which
# fwrelease (firmware/) finds once per boot from the partition hashes and the
# table the vendor tree installs (/vendor/etc/diamaneos/firmware-releases.txt).
PRODUCT_PACKAGES += fwrelease

# KeyMint's certificate requests carry the PRODUCT_*_FOR_ATTESTATION names. In a
# boot with DiamaneOS's key KeyMint has none, and rkpnames (rkpnames/) stores
# them there once.
PRODUCT_PACKAGES += rkpnames

# The factory's KeyMint and Widevine storage on persist is mounted read-only
# (boot/init.qcom.rc). tee_storage_release (teestorage/) freezes persist at the
# end of a shutdown and removes those mounts, so that it is unmounted cleanly.
PRODUCT_PACKAGES += tee_storage_release

# Display composition settings the selected Qualcomm composer and SurfaceFlinger
# expect, from the stock vendor build.prop, with three exceptions:
# - no touch timer override: stock's 3500000 ms keeps touch boost active for
#   about 58 minutes and blocks idle refresh-rate drops. SurfaceFlinger's
#   default (200 ms, as in Qualcomm's display config) applies instead.
# - the idle timer is 1500 ms instead of stock's 3500 ms, so a still screen
#   drops to the idle refresh rate 2 s sooner: 30 Hz while the screen is on
#   outside battery saver (config_screenOnMinRefreshRate), the panel's 10 Hz
#   otherwise. Touch still raises the rate at once through the touch timer.
# - debug.sf.hw, debug.sf.latch_unsignaled and
#   debug.sf.enable_advanced_sf_phase_offset are left out: nothing in this
#   platform, the display HAL or the stock vendor files reads them
#   (unsignaled latching is debug.sf.auto_latch_unsignaled).
# These properties are the second block below.

# Encrypted microSD (adopted storage): metadata encryption with
# dm-default-key AES-256-XTS, and file encryption v2 with AES-256-XTS contents
# and AES-256-HCTR2 names (wide-block, so names sharing a prefix don't share
# ciphertext). The card has no inline crypto engine, so no wrapped keys. These
# are the card format's constants: changing one strands adopted cards.
PRODUCT_VENDOR_PROPERTIES += \
    ro.crypto.volume.metadata.method=dm-default-key \
    ro.crypto.volume.metadata.encryption=aes-256-xts \
    ro.crypto.volume.options=aes-256-xts:aes-256-hctr2:v2

PRODUCT_VENDOR_PROPERTIES += \
    ro.surface_flinger.use_color_management=true \
    ro.surface_flinger.protected_contents=true \
    ro.surface_flinger.use_content_detection_for_refresh_rate=true \
    ro.surface_flinger.set_idle_timer_ms=1500 \
    ro.surface_flinger.force_hwc_copy_for_virtual_displays=true \
    ro.surface_flinger.max_frame_buffer_acquired_buffers=3 \
    ro.surface_flinger.max_virtual_display_dimension=4096 \
    ro.surface_flinger.clear_slots_with_set_layer_buffer=false \
    ro.surface_flinger.supports_background_blur=0 \
    ro.surface_flinger.has_wide_color_display=true \
    ro.surface_flinger.has_HDR_display=true \
    ro.surface_flinger.wcg_composition_dataspace=143261696 \
    persist.sys.sf.color_saturation=1.0 \
    debug.sf.auto_latch_unsignaled=1 \
    debug.sf.disable_client_composition_cache=0 \
    debug.sf.enable_gl_backpressure=1 \
    debug.sf.use_phase_offsets_as_durations=1 \
    debug.sf.late.app.duration=16600000 \
    debug.sf.early.app.duration=16600000 \
    debug.sf.earlyGl.app.duration=16600000 \
    debug.sf.early.sf.duration=16600000 \
    debug.sf.earlyGl.sf.duration=16600000 \
    debug.sf.late.sf.duration=10500000 \
    debug.sf.predict_hwc_composition_strategy=0 \
    debug.sf.treat_170m_as_sRGB=1 \
    vendor.gralloc.disable_ubwc=0 \
    vendor.display.disable_scaler=0 \
    vendor.display.disable_excl_rect=0 \
    vendor.display.disable_excl_rect_partial_fb=1 \
    vendor.display.comp_mask=0 \
    vendor.display.enable_optimize_refresh=0 \
    vendor.display.use_smooth_motion=1 \
    vendor.display.disable_stc_dimming=1 \
    vendor.display.enable_dpps_dynamic_fps=1 \
    vendor.display.vds_allow_hwc=1 \
    vendor.display.enable_async_vds_creation=1 \
    vendor.display.enable_rounded_corner=1 \
    vendor.display.disable_3d_adaptive_tm=1 \
    vendor.display.disable_sdr_dimming=0 \
    vendor.display.enable_rc_support=1 \
    vendor.display.disable_sdr_histogram=1 \
    vendor.display.enable_hdr10_gpu_target=1 \
    vendor.display.enable_display_extensions=1 \
    vendor.display.disable_offline_rotator=1 \
    vendor.display.enable_async_powermode=0 \
    vendor.display.disable_hw_recovery_dump=1 \
    vendor.display.enable_early_wakeup=1

# Declare the phone baseline and the hardware features the device supports.
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/handheld_core_hardware.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/handheld_core_hardware.xml \
    frameworks/native/data/etc/android.hardware.touchscreen.multitouch.jazzhand.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.touchscreen.multitouch.jazzhand.xml \
    frameworks/native/data/etc/android.hardware.opengles.aep.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.opengles.aep.xml \
    frameworks/native/data/etc/android.hardware.vulkan.level-1.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.vulkan.level-1.xml \
    frameworks/native/data/etc/android.hardware.vulkan.compute-0.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.vulkan.compute-0.xml \
    frameworks/native/data/etc/android.hardware.vulkan.version-1_3.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.vulkan.version-1_3.xml \
    frameworks/native/data/etc/android.hardware.keystore.app_attest_key.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.keystore.app_attest_key.xml \
    frameworks/native/data/etc/android.hardware.usb.host.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.usb.host.xml \
    frameworks/native/data/etc/android.hardware.usb.accessory.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.usb.accessory.xml \
    frameworks/native/data/etc/android.software.verified_boot.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.software.verified_boot.xml \
    frameworks/native/data/etc/android.software.midi.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.software.midi.xml

# The dEQP level Fairphone declares for the same Adreno driver files.
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.software.opengles.deqp.level-2023-03-01.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.software.opengles.deqp.level.xml \
    frameworks/native/data/etc/android.software.vulkan.deqp.level-2023-03-01.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.software.vulkan.deqp.level.xml

# The KeyMint version, 3 as in the VINTF manifest.
PRODUCT_PACKAGES += android.hardware.hardware_keystore_V3.xml

# Sensors: the AOSP multi-HAL loads the sub-HALs in /vendor/etc/sensors/hals.conf,
# which the generated vendor tree derives from stock with only the Qualcomm
# sub-HAL. The AOSP dynamic-sensor sub-HAL (HID sensors such as head trackers)
# is not installed: the HAL has no hidraw access, so it could not serve one.
PRODUCT_PACKAGES += \
    android.hardware.sensors-service.multihal

# Tap to wake and Tap to check phone: the touch controller's double and single
# tap as sensors, from the sub-HAL in sensors/, which the multi-HAL loads from
# the odm partition.
PRODUCT_PACKAGES += \
    fp6_odm_sensors_hals_conf \
    sensors.fp6.tap

# Sensors served by the ADSP through the sensors multi-HAL (the stock set
# without the dynamic head tracker).
PRODUCT_COPY_FILES += \
    $(foreach f,accelerometer barometer compass gyroscope light proximity stepcounter stepdetector, \
        frameworks/native/data/etc/android.hardware.sensor.$(f).xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.sensor.$(f).xml)

# As stock: filter magnetometer samples (the sub-HAL's default is off), and do
# not offer sensor direct channels, which stock never enabled (the sub-HAL's
# default is on). vendor_init may set them (sepolicy/fp6/platform.te).
PRODUCT_VENDOR_PROPERTIES += \
    persist.vendor.sensors.enable.mag_filter=true \
    persist.vendor.sensors.support_direct_channel=false

# Match the trusted-execution backend selected by the authenticated stock image.
PRODUCT_VENDOR_PROPERTIES += vendor.gatekeeper.is_security_level_spu=0

# The generated selection owns remaining HAL packages, dependencies, properties and
# notices. Absence is an error: do not silently omit required hardware inputs.
$(call inherit-product, vendor/fairphone/FP6/device-vendor.mk)
# Kernel artifacts are produced from the independently pinned kernel workspace.
$(call inherit-product, device/fairphone/FP6-kernel/device-kernel.mk)
# The kernel's GPL-2.0 text and source location, in the vendor licence list.
PRODUCT_PACKAGES += fp6_kernel_notice

# Source-built protected VM firmware for the FP6 pvmfw partitions.
PRODUCT_BUILD_PVMFW_IMAGE := true

# Recovery applies update packages from adb sideload with this tool.
PRODUCT_PACKAGES += update_engine_sideload

AB_OTA_UPDATER := true
AB_OTA_PARTITIONS += \
    boot \
    dtbo \
    init_boot \
    odm \
    product \
    pvmfw \
    recovery \
    system \
    system_dlkm \
    system_ext \
    vbmeta \
    vbmeta_system \
    vendor \
    vendor_boot \
    vendor_dlkm

# FP6 controller and the native gadget service, with FunctionFS MTP/PTP.
PRODUCT_VENDOR_PROPERTIES += \
    vendor.usb.controller=a600000.dwc3 \
    vendor.usb.use_ffs_mtp=1 \
    vendor.usb.use_gadget_hal=1 \
    ro.vendor.usb.gadget.pullup_policy=/sys/devices/platform/soc/a600000.ssusb/data_path_enable \
    vendor.usb.rndis.func.name=rndis \
    vendor.usb.ncm.func.name=ncm

# MTP cancels pending transfers in one batch, as stock. On the DWC3 controller,
# cancelling them one by one fails after the first, which by the code aborts
# PC-to-phone copies of 4 GB or more.
PRODUCT_VENDOR_PROPERTIES += sys.usb.mtp.batchcancel=1

# USB tethering over NCM, as Pixels: Tethering defaults to RNDIS, which this
# kernel does not build. With the overlay the gadget HAL links ncm.gs6 (created
# by init.qcom.usb.rc) through the "ncm" and "ncm,adb" compositions. The usb0
# interface matches Tethering's default USB pattern.
PRODUCT_PACKAGES += FP6TetheringOverlay

# Wi-Fi capabilities from Fairphone's Wi-Fi resource overlays: MAC address
# randomisation, screen-off scans, bands and SAR transmit limits.
PRODUCT_PACKAGES += FP6WifiOverlay

# Secure NFC ("Require device unlock for NFC"), on by default as on Pixels.
PRODUCT_PACKAGES += FP6NfcOverlay
