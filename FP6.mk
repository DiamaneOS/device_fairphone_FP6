# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The DiamaneOS Project

# SD cards and USB drives are served from a protected VM (vendor/diamaneos
# fsvm). Set before vendor/diamaneos/product.mk, which reads it.
DIAMANEOS_FS_IN_VM := true

# Android framework inheritance comes from the authenticated GrapheneOS tree.
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit_only.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/generic_ramdisk.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/generic_system.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/handheld_system_ext.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/telephony_system_ext.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/aosp_product.mk)
$(call inherit-product, device/fairphone/FP6/device.mk)
$(call inherit-product, vendor/diamaneos/product.mk)

# Fairphone's stock product identity, as GrapheneOS keeps Google's for Pixels:
# Google blocks a DiamaneOS-branded identity as an uncertified device.
# DiamaneOS stays the name people see (setup, About, system label, boot). The
# build ID, number, variant and keys in the fingerprint are DiamaneOS's own.
PRODUCT_NAME := FP6
PRODUCT_DEVICE := FP6
PRODUCT_MODEL := The Fairphone (Gen. 6)
PRODUCT_MANUFACTURER := Fairphone
PRODUCT_BRAND := Fairphone
