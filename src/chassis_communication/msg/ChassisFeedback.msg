# Decoded MCU feedback. Values remain in the firmware world frame and in the
# protocol's integer units; the CAN bridge does not rescale or transform them.
# The MCU provides no timestamp, so header.stamp is the Raspberry Pi receive time.
std_msgs/Header header

# World-frame position in millimeters.
int16 x_mm
int16 y_mm

# World-frame yaw in 0.01 degree units (actual degrees * 100).
int16 yaw_centi_deg

