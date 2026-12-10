# A41: Firefox VA-API hardware decode (v4l2_request driver on the cedrus
# VPU). The .desktop entries set these in their Exec line; this file covers
# firefox-esr launched from a terminal (login shells read profile.d).
export LIBVA_DRIVER_NAME=v4l2_request
export MOZ_DISABLE_RDD_SANDBOX=1
