# FP6 Settings overlay

## Switches and lists

- `config_show_smooth_display`: show Display > Smooth display.
- `config_show_hardware_video_decoding`: show Security & privacy > Exploit
  protection > Hardware video decoding (device `media/media.mk`).
- `config_hardware_video_decoding_protected_video`: off, so Protected video
  only is shown disabled and Never is the default (no secure decoders).
- `config_hardware_video_decoding_selected_apps`: on, so Selected apps is
  offered, with its app list (device `media/media.mk`).
- `config_remote_key_provisioning_choice`: off, so Network & internet shows no
  remote key provisioning choice (the secure world refuses it while yellow).
- `config_color_mode_options_values`: pairs Settings' colour-mode names with
  the panel's modes (0 natural, 256 boosted, 257 adaptive).
  - Keep its length and order equal to Settings' own names list. A length
    mismatch crashes Settings > Display.

## Strings

- `tally_firmware_release` (`firmware_strings.xml`): About phone > Android version shows the firmware row as
  "Fairphone firmware". Settings' own label is "Device firmware".

## Side fingerprint sensor education

- AOSP's side-sensor animations draw a tablet with the sensor on its top edge.
- `make_fingerprint_edu.py` derives the files in `res/raw` from AOSP Settings'
  `fingerprint_edu_lottie_portrait_bottom_right.json` (Apache-2.0).
  - The device outline has the FP6's proportions.
  - The sensor sits on the right edge, 44% of the way down, where the
    fingerprint HAL reports it (y 1100 of 2484).
  - Choreography, colours and layer names (used by Settings' light-theme
    colour mapping) are AOSP's.
- Settings picks the file by display rotation, and uses the `folded_*` names
  whenever the smallest screen width is below 600 dp.
  - The FP6 is 372 dp wide (1116 px at 480 dpi), so the `folded_*` files are
    the ones shown.
  - The other four are identical copies, in case that ever changes.
- Display rotation 0 shows `*_top_right`, 90 `*_top_left`, 180 `*_bottom_left`
  and 270 `*_bottom_right`.
  - Their root rotations (90, 0, 270, 180 degrees) keep the drawn sensor on
    the phone's right edge.
- The side-sensor description uses Settings' translated
  `security_settings_enroll_find_sensor_right_side_message` text in every
  locale instead of the Pixel hardware description.

Regenerate the animations after an AOSP update:

```
make_fingerprint_edu.py packages/apps/Settings/res/raw/fingerprint_edu_lottie_portrait_bottom_right.json res/raw
```

## USB-C port summary

- Security & privacy > Exploit protection > USB-C port > Off: GrapheneOS's
  summary says Off turns off the port.
- On the FP6, Off turns off USB data and charging, while the ADSP firmware
  keeps running Type-C and USB PD.
- The overlay's summary names those two and keeps GrapheneOS's note on the
  separate charging mode.
- GrapheneOS ships these strings in English only, so the overlay has no
  translations either.

## Charge limit

- Settings > Battery > Charging optimization is GrapheneOS's charge limit
  screen. Its strings are empty in GrapheneOS Settings, and Pixel builds fill
  them from the stock Pixel apps.
- `charge_limit_strings.xml` gives them English text.
  - "Off" is Settings' own `switch_off_text`, in every locale.
  - German, French, Spanish and Italian for the rest were written for
    DiamaneOS. Other languages show English.
- While the limit holds, Settings and the lock screen show Android's own
  translated "Charging on hold to protect battery".
