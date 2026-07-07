#include "pressure_gesture.h"

#include "usb_hid_mouse.h"

#define FINGER_INDEX             3
#define FINGER_MIDDLE            1
#define FINGER_RING              2
#define FINGER_LITTLE            0

#define PRESSURE_PRESS_MV        600
#define PRESSURE_RELEASE_MV      250
#define PRESSURE_LONG_PRESS_MS   600
#define PRESSURE_REPEAT_MS       180
#define PRESSURE_CLICK_MAX_MS    450
#define IMU_TOGGLE_PRESS_MV      450
#define IMU_TOGGLE_RELEASE_MV    350

#define IMU_MOUSE_ENABLE         1
#define IMU_NEAI_OBSERVE_ENABLE  1
#define IMU_SAMPLE_PERIOD_MS     50
#define IMU_GRAVITY_GYRO_SIGN    (-1)
#define IMU_GYRO_GRAVITY_NUM     87
#define IMU_GYRO_GRAVITY_DEN     1000000
#define IMU_GRAVITY_ALPHA_NUM    4
#define IMU_GRAVITY_ALPHA_DEN    100
#define IMU_ACC_MAG_TARGET_MG    1000
#define IMU_ACC_MAG_TOL_MG       220
#define IMU_ORIENT_FLAT_Z_MG     650
#define IMU_ORIENT_VERTICAL_Z_MG 620
#define IMU_ORIENT_PLANE_G_MG    550
#define IMU_ORIENT_STABLE_FRAMES 2
#define IMU_CURSOR_X_SIGN        (-1)
#define IMU_CURSOR_Y_SIGN        (-1)
#define IMU_ARM_CALIB_FRAMES     20
#define IMU_ARM_STILL_GYRO_DPS10 250
#define IMU_STILL_BIAS_GYRO_DPS10 180
#define IMU_MOUSE_MAX_STEP       30
#define IMU_GYRO_FALLBACK_DEADZONE_DPS10 80
#define IMU_GYRO_FALLBACK_SCALE_DPS10    25
#define IMU_NEAI_STRIDE_FRAMES           4
#define IMU_NEAI_CLASS_TRANSITION_V2H    0
#define IMU_NEAI_CLASS_TRANSITION_H2V    1
#define IMU_NEAI_CLASS_MOVE_VERTICAL     2
#define IMU_NEAI_CLASS_MOVE_HORIZONTAL   3
#define IMU_NEAI_CLASS_IDLE_VERTICAL     4
#define IMU_NEAI_CLASS_IDLE_HORIZONTAL   5
#define IMU_NEAI_LOG_EVERY_WINDOWS       8

#if IMU_NEAI_OBSERVE_ENABLE
#include "nanoedge/NanoEdgeAI.h"
#endif

typedef struct
{
    rt_uint8_t down;
    rt_uint8_t hold_active;
    rt_tick_t down_tick;
    rt_tick_t last_repeat_tick;
} finger_state_t;

typedef enum
{
    IMU_CURSOR_MODE_HORIZONTAL = 0,
    IMU_CURSOR_MODE_VERTICAL = 1
} imu_cursor_mode_t;

typedef enum
{
    IMU_STATUS_UNKNOWN = 0,
    IMU_STATUS_OFF,
    IMU_STATUS_ARMING,
    IMU_STATUS_HORIZONTAL,
    IMU_STATUS_VERTICAL
} imu_status_t;

static imu_cursor_mode_t imu_cursor_detect_mode(const mouse_packet_t *packet);
static void imu_status_set(imu_status_t status);

static finger_state_t s_fingers[MOUSE_PACKET_CHANNELS];
#if IMU_MOUSE_ENABLE
static rt_uint8_t s_imu_mouse_active;
static rt_uint8_t s_imu_gravity_ready;
static rt_uint8_t s_imu_arming;
static rt_uint8_t s_imu_arm_samples;
static rt_int32_t s_imu_arm_gyro_sum[MOUSE_PACKET_IMU_AXES];
static rt_int16_t s_imu_gyro_bias_dps10[MOUSE_PACKET_IMU_AXES];
static rt_int16_t s_imu_accum_x;
static rt_int16_t s_imu_accum_y;
static imu_cursor_mode_t s_imu_cursor_mode;
static imu_cursor_mode_t s_imu_cursor_candidate;
static rt_uint8_t s_imu_cursor_candidate_frames;
static imu_status_t s_imu_status;
#if IMU_NEAI_OBSERVE_ENABLE
static rt_uint8_t s_neai_initialized;
static rt_uint8_t s_neai_samples;
static rt_uint8_t s_neai_stride_frames;
static int s_neai_last_class;
static float s_neai_last_confidence;
static rt_uint8_t s_neai_log_windows;
static float s_neai_input[NEAI_INPUT_SIGNAL_LENGTH * NEAI_INPUT_AXIS_NUMBER];
static float s_neai_probabilities[NEAI_NUMBER_OF_CLASSES];
#endif
#endif

static rt_uint32_t elapsed_ms(rt_tick_t since)
{
    return (rt_uint32_t)((rt_tick_get() - since) * 1000 / RT_TICK_PER_SECOND);
}

static void mouse_click(rt_device_t hid, rt_uint8_t button)
{
    usb_hid_mouse_send(hid, button, 0, 0, 0);
    rt_thread_mdelay(30);
    usb_hid_mouse_release_all(hid);
}

static void mouse_wheel(rt_device_t hid, rt_int8_t wheel)
{
    usb_hid_mouse_send(hid, 0, 0, 0, wheel);
    rt_thread_mdelay(20);
    usb_hid_mouse_release_all(hid);
}

static rt_uint8_t finger_pressed(const mouse_packet_t *packet, rt_uint8_t finger)
{
    if (finger >= MOUSE_PACKET_CHANNELS)
    {
        return 0;
    }

    return packet->pressure_mv[finger] >= PRESSURE_PRESS_MV;
}

static rt_uint8_t finger_released(const mouse_packet_t *packet, rt_uint8_t finger)
{
    if (finger >= MOUSE_PACKET_CHANNELS)
    {
        return 0;
    }

    return packet->pressure_mv[finger] <= PRESSURE_RELEASE_MV;
}

#if IMU_MOUSE_ENABLE
static rt_int32_t abs_i32(rt_int32_t value)
{
    return value < 0 ? -value : value;
}

static rt_int32_t clamp_i32(rt_int32_t value, rt_int32_t limit)
{
    if (value > limit)
    {
        return limit;
    }

    if (value < -limit)
    {
        return -limit;
    }

    return value;
}

static rt_int8_t gyro_to_mouse_step(rt_int16_t gyro_dps10, rt_int16_t *accum)
{
    rt_int32_t value;

    if (gyro_dps10 > -IMU_GYRO_FALLBACK_DEADZONE_DPS10 &&
        gyro_dps10 < IMU_GYRO_FALLBACK_DEADZONE_DPS10)
    {
        *accum = 0;
        return 0;
    }

    *accum = (rt_int16_t)(*accum + gyro_dps10);
    value = *accum / IMU_GYRO_FALLBACK_SCALE_DPS10;
    *accum = (rt_int16_t)(*accum % IMU_GYRO_FALLBACK_SCALE_DPS10);
    value = clamp_i32(value, IMU_MOUSE_MAX_STEP);

    if (value == IMU_MOUSE_MAX_STEP || value == -IMU_MOUSE_MAX_STEP)
    {
        *accum = 0;
    }

    return (rt_int8_t)value;
}

static rt_uint8_t acc_magnitude_trusted(const mouse_packet_t *packet)
{
    long long ax = packet->accel_mg[0];
    long long ay = packet->accel_mg[1];
    long long az = packet->accel_mg[2];
    long long mag_sq = ax * ax + ay * ay + az * az;
    long long low = IMU_ACC_MAG_TARGET_MG - IMU_ACC_MAG_TOL_MG;
    long long high = IMU_ACC_MAG_TARGET_MG + IMU_ACC_MAG_TOL_MG;

    return (mag_sq >= low * low && mag_sq <= high * high) ? 1 : 0;
}

static rt_int32_t gyro_activity_dps10(const mouse_packet_t *packet)
{
    rt_int32_t gx = packet->gyro_dps10[0] - s_imu_gyro_bias_dps10[0];
    rt_int32_t gy = packet->gyro_dps10[1] - s_imu_gyro_bias_dps10[1];
    rt_int32_t gz = packet->gyro_dps10[2] - s_imu_gyro_bias_dps10[2];

    return abs_i32(gx) + abs_i32(gy) + abs_i32(gz);
}

static rt_int32_t raw_gyro_activity_dps10(const mouse_packet_t *packet)
{
    return abs_i32(packet->gyro_dps10[0]) +
           abs_i32(packet->gyro_dps10[1]) +
           abs_i32(packet->gyro_dps10[2]);
}

static void imu_motion_reset(void)
{
    s_imu_accum_x = 0;
    s_imu_accum_y = 0;
}

#if IMU_NEAI_OBSERVE_ENABLE
static void imu_neai_reset_window(void)
{
    s_neai_samples = 0;
    s_neai_stride_frames = 0;
    s_neai_last_class = -1;
    s_neai_last_confidence = 0.0f;
    s_neai_log_windows = 0;
}

static void imu_neai_init_once(void)
{
    enum neai_state state;

    if (s_neai_initialized)
    {
        return;
    }

    state = neai_classification_init();
    s_neai_initialized = (state == NEAI_OK) ? 1 : 0;
    rt_kprintf("imu_mouse neai_init=%d len=%d axes=%d classes=%d\n",
               state,
               neai_get_input_signal_size(),
               neai_get_axis_number(),
               neai_get_number_of_classes());
}

static void imu_neai_store_sample(rt_uint8_t sample_index, const mouse_packet_t *packet)
{
    rt_uint16_t offset = (rt_uint16_t)sample_index * NEAI_INPUT_AXIS_NUMBER;

    s_neai_input[offset + 0] = (float)packet->accel_mg[0] / 1000.0f;
    s_neai_input[offset + 1] = (float)packet->accel_mg[1] / 1000.0f;
    s_neai_input[offset + 2] = (float)packet->accel_mg[2] / 1000.0f;
    s_neai_input[offset + 3] = (float)packet->gyro_dps10[0] / 10.0f;
    s_neai_input[offset + 4] = (float)packet->gyro_dps10[1] / 10.0f;
    s_neai_input[offset + 5] = (float)packet->gyro_dps10[2] / 10.0f;
}

static void imu_neai_shift_window(void)
{
    rt_uint16_t i;

    for (i = 0; i < (NEAI_INPUT_SIGNAL_LENGTH - 1) * NEAI_INPUT_AXIS_NUMBER; i++)
    {
        s_neai_input[i] = s_neai_input[i + NEAI_INPUT_AXIS_NUMBER];
    }
}

static const char *imu_neai_class_name(int id_class)
{
    switch (id_class)
    {
    case IMU_NEAI_CLASS_TRANSITION_V2H:
        return "transition_v2h";

    case IMU_NEAI_CLASS_TRANSITION_H2V:
        return "transition_h2v";

    case IMU_NEAI_CLASS_MOVE_VERTICAL:
        return "move_vertical";

    case IMU_NEAI_CLASS_MOVE_HORIZONTAL:
        return "move_horizontal";

    case IMU_NEAI_CLASS_IDLE_VERTICAL:
        return "idle_vertical";

    case IMU_NEAI_CLASS_IDLE_HORIZONTAL:
        return "idle_horizontal";

    default:
        return "unknown";
    }
}

static void imu_neai_observe(const mouse_packet_t *packet)
{
    enum neai_state state;
    int id_class = -1;
    float confidence;

    if (!s_neai_initialized)
    {
        return;
    }

    if (s_neai_samples < NEAI_INPUT_SIGNAL_LENGTH)
    {
        imu_neai_store_sample(s_neai_samples, packet);
        s_neai_samples++;
        if (s_neai_samples < NEAI_INPUT_SIGNAL_LENGTH)
        {
            return;
        }
    }
    else
    {
        imu_neai_shift_window();
        imu_neai_store_sample(NEAI_INPUT_SIGNAL_LENGTH - 1, packet);
        s_neai_stride_frames++;
        if (s_neai_stride_frames < IMU_NEAI_STRIDE_FRAMES)
        {
            return;
        }
        s_neai_stride_frames = 0;
    }

    state = neai_classification(s_neai_input, s_neai_probabilities, &id_class);
    if (state != NEAI_OK ||
        id_class < 0 ||
        id_class >= NEAI_NUMBER_OF_CLASSES)
    {
        return;
    }

    confidence = s_neai_probabilities[id_class];
    s_neai_last_class = id_class;
    s_neai_last_confidence = confidence;
    s_neai_log_windows++;
    if (s_neai_log_windows >= IMU_NEAI_LOG_EVERY_WINDOWS)
    {
        s_neai_log_windows = 0;
        rt_kprintf("imu_mouse neai_observe class=%s conf=%d current_mode=%s\n",
                   imu_neai_class_name(s_neai_last_class),
                   (int)(s_neai_last_confidence * 1000.0f),
                   s_imu_cursor_mode == IMU_CURSOR_MODE_HORIZONTAL ?
                   "horizontal" : "vertical");
    }
}
#endif

static const char *imu_status_name(imu_status_t status)
{
    switch (status)
    {
    case IMU_STATUS_OFF:
        return "off";
    case IMU_STATUS_ARMING:
        return "arming";
    case IMU_STATUS_HORIZONTAL:
        return "horizontal";
    case IMU_STATUS_VERTICAL:
        return "vertical";
    default:
        return "unknown";
    }
}

static void imu_status_set(imu_status_t status)
{
    if (s_imu_status == status)
    {
        return;
    }

    s_imu_status = status;
    rt_kprintf("imu_mouse state=%s\n", imu_status_name(status));
}

static void imu_arm_begin(void)
{
    s_imu_gravity_ready = 0;
    s_imu_arming = 1;
    s_imu_arm_samples = 0;
    s_imu_arm_gyro_sum[0] = 0;
    s_imu_arm_gyro_sum[1] = 0;
    s_imu_arm_gyro_sum[2] = 0;
    s_imu_cursor_candidate_frames = 0;
    imu_motion_reset();
#if IMU_NEAI_OBSERVE_ENABLE
    imu_neai_reset_window();
#endif
    imu_status_set(IMU_STATUS_ARMING);
}

static void imu_mouse_stop(void)
{
    s_imu_gravity_ready = 0;
    s_imu_arming = 0;
    s_imu_arm_samples = 0;
    s_imu_arm_gyro_sum[0] = 0;
    s_imu_arm_gyro_sum[1] = 0;
    s_imu_arm_gyro_sum[2] = 0;
    s_imu_cursor_candidate_frames = 0;
    imu_motion_reset();
#if IMU_NEAI_OBSERVE_ENABLE
    imu_neai_reset_window();
#endif
    imu_status_set(IMU_STATUS_OFF);
}

static rt_uint8_t imu_arm_update(const mouse_packet_t *packet)
{
    if (!s_imu_arming)
    {
        return 1;
    }

    if (!acc_magnitude_trusted(packet) ||
        raw_gyro_activity_dps10(packet) > IMU_ARM_STILL_GYRO_DPS10)
    {
        s_imu_arm_samples = 0;
        s_imu_arm_gyro_sum[0] = 0;
        s_imu_arm_gyro_sum[1] = 0;
        s_imu_arm_gyro_sum[2] = 0;
        imu_motion_reset();
        return 0;
    }

    s_imu_arm_gyro_sum[0] += packet->gyro_dps10[0];
    s_imu_arm_gyro_sum[1] += packet->gyro_dps10[1];
    s_imu_arm_gyro_sum[2] += packet->gyro_dps10[2];
    s_imu_arm_samples++;

    if (s_imu_arm_samples < IMU_ARM_CALIB_FRAMES)
    {
        return 0;
    }

    s_imu_gyro_bias_dps10[0] =
        (rt_int16_t)(s_imu_arm_gyro_sum[0] / IMU_ARM_CALIB_FRAMES);
    s_imu_gyro_bias_dps10[1] =
        (rt_int16_t)(s_imu_arm_gyro_sum[1] / IMU_ARM_CALIB_FRAMES);
    s_imu_gyro_bias_dps10[2] =
        (rt_int16_t)(s_imu_arm_gyro_sum[2] / IMU_ARM_CALIB_FRAMES);
    s_imu_cursor_mode = imu_cursor_detect_mode(packet);
    s_imu_cursor_candidate = s_imu_cursor_mode;
    s_imu_cursor_candidate_frames = 0;
    s_imu_arming = 0;
    s_imu_gravity_ready = 1;
    imu_motion_reset();
    imu_status_set(s_imu_cursor_mode == IMU_CURSOR_MODE_HORIZONTAL ?
                   IMU_STATUS_HORIZONTAL : IMU_STATUS_VERTICAL);
    return 0;
}

static void imu_bias_update_when_still(const mouse_packet_t *packet)
{
    if (acc_magnitude_trusted(packet) &&
        gyro_activity_dps10(packet) <= IMU_STILL_BIAS_GYRO_DPS10)
    {
        s_imu_gyro_bias_dps10[0] =
            (rt_int16_t)((31 * s_imu_gyro_bias_dps10[0] + packet->gyro_dps10[0]) / 32);
        s_imu_gyro_bias_dps10[1] =
            (rt_int16_t)((31 * s_imu_gyro_bias_dps10[1] + packet->gyro_dps10[1]) / 32);
        s_imu_gyro_bias_dps10[2] =
            (rt_int16_t)((31 * s_imu_gyro_bias_dps10[2] + packet->gyro_dps10[2]) / 32);
    }
}

static imu_cursor_mode_t imu_cursor_detect_mode(const mouse_packet_t *packet)
{
    rt_int32_t ax = abs_i32(packet->accel_mg[0]);
    rt_int32_t ay = abs_i32(packet->accel_mg[1]);
    rt_int32_t az = abs_i32(packet->accel_mg[2]);
    rt_int32_t plane_g = ax > ay ? ax : ay;

    if (s_imu_cursor_mode == IMU_CURSOR_MODE_HORIZONTAL)
    {
        if (az <= IMU_ORIENT_VERTICAL_Z_MG && plane_g >= IMU_ORIENT_PLANE_G_MG)
        {
            return IMU_CURSOR_MODE_VERTICAL;
        }
        return IMU_CURSOR_MODE_HORIZONTAL;
    }

    if (az >= IMU_ORIENT_FLAT_Z_MG)
    {
        return IMU_CURSOR_MODE_HORIZONTAL;
    }

    return IMU_CURSOR_MODE_VERTICAL;
}
static void imu_cursor_mode_update(const mouse_packet_t *packet)
{
    imu_cursor_mode_t detected = imu_cursor_detect_mode(packet);

    if (detected == s_imu_cursor_mode)
    {
        s_imu_cursor_candidate = detected;
        s_imu_cursor_candidate_frames = 0;
        return;
    }

    if (detected != s_imu_cursor_candidate)
    {
        s_imu_cursor_candidate = detected;
        s_imu_cursor_candidate_frames = 1;
        return;
    }

    if (s_imu_cursor_candidate_frames < IMU_ORIENT_STABLE_FRAMES)
    {
        s_imu_cursor_candidate_frames++;
    }

    if (s_imu_cursor_candidate_frames >= IMU_ORIENT_STABLE_FRAMES)
    {
        s_imu_cursor_mode = detected;
        s_imu_cursor_candidate_frames = 0;
        imu_motion_reset();
        imu_status_set(s_imu_cursor_mode == IMU_CURSOR_MODE_HORIZONTAL ?
                       IMU_STATUS_HORIZONTAL : IMU_STATUS_VERTICAL);
    }
}

static rt_uint8_t handle_imu_mouse(rt_device_t hid, const mouse_packet_t *packet)
{
    rt_int8_t dx;
    rt_int8_t dy;
    rt_uint8_t buttons = 0;
    rt_int16_t gyro_normal_dps10;

    if (!s_imu_mouse_active)
    {
        /* keep drag alive even when IMU mouse is off */
        if (s_fingers[FINGER_INDEX].hold_active)
        {
            usb_hid_mouse_send(hid, USB_HID_MOUSE_LEFT, 0, 0, 0);
            return 1;
        }
        imu_mouse_stop();
        return 0;
    }

    if (!s_imu_gravity_ready && !s_imu_arming)
    {
        imu_arm_begin();
    }

    if (!imu_arm_update(packet))
    {
#if IMU_NEAI_OBSERVE_ENABLE
        imu_neai_observe(packet);
#endif
        return 0;
    }

    if (finger_pressed(packet, FINGER_RING))
    {
        s_imu_accum_x = 0;
        imu_motion_reset();
        return 0;
    }

    imu_bias_update_when_still(packet);
    imu_cursor_mode_update(packet);
#if IMU_NEAI_OBSERVE_ENABLE
    imu_neai_observe(packet);
#endif

    dx = 0;
    dy = 0;
    gyro_normal_dps10 =
        (rt_int16_t)(packet->gyro_dps10[2] - s_imu_gyro_bias_dps10[2]);

    if (s_imu_cursor_mode == IMU_CURSOR_MODE_HORIZONTAL)
    {
        dx = (rt_int8_t)(IMU_CURSOR_X_SIGN *
                         gyro_to_mouse_step(gyro_normal_dps10, &s_imu_accum_x));
        s_imu_accum_y = 0;
    }
    else
    {
        dy = (rt_int8_t)(IMU_CURSOR_Y_SIGN *
                         gyro_to_mouse_step(gyro_normal_dps10, &s_imu_accum_y));
        s_imu_accum_x = 0;
    }

    if (dx == 0 && dy == 0)
    {
        return 0;
    }

    if (s_fingers[FINGER_INDEX].hold_active)
    {
        buttons |= USB_HID_MOUSE_LEFT;
    }

    usb_hid_mouse_send(hid, buttons, dx, dy, 0);
    return 1;
}
#endif

static rt_uint8_t handle_index(rt_device_t hid,
                               const mouse_packet_t *packet,
                               finger_state_t *state)
{
    rt_uint32_t held_ms;

    if (!state->down && finger_pressed(packet, FINGER_INDEX))
    {
        state->down = 1;
        state->hold_active = 0;
        state->down_tick = rt_tick_get();
        return 1;
    }

    if (state->down && !state->hold_active)
    {
        held_ms = elapsed_ms(state->down_tick);
        if (held_ms >= PRESSURE_LONG_PRESS_MS)
        {
            usb_hid_mouse_send(hid, USB_HID_MOUSE_LEFT, 0, 0, 0);
            state->hold_active = 1;
            return 1;
        }
    }

    if (state->down && finger_released(packet, FINGER_INDEX))
    {
        held_ms = elapsed_ms(state->down_tick);
        state->down = 0;

        if (state->hold_active)
        {
            state->hold_active = 0;
            usb_hid_mouse_release_all(hid);
        }
        else if (held_ms <= PRESSURE_CLICK_MAX_MS)
        {
            mouse_click(hid, USB_HID_MOUSE_LEFT);
        }

        return 1;
    }

    return 0;
}

static rt_uint8_t handle_middle(rt_device_t hid,
                                const mouse_packet_t *packet,
                                finger_state_t *state)
{
    if (!state->down && finger_pressed(packet, FINGER_MIDDLE))
    {
        state->down = 1;
        state->down_tick = rt_tick_get();
        return 1;
    }

    if (state->down && finger_released(packet, FINGER_MIDDLE))
    {
        rt_uint32_t held_ms = elapsed_ms(state->down_tick);
        state->down = 0;
        if (held_ms <= PRESSURE_CLICK_MAX_MS)
        {
            mouse_click(hid, USB_HID_MOUSE_RIGHT);
        }
        return 1;
    }

    return 0;
}

static rt_uint8_t handle_ring_and_little(rt_device_t hid,
                                         const mouse_packet_t *packet)
{
    finger_state_t *ring = &s_fingers[FINGER_RING];
    finger_state_t *little = &s_fingers[FINGER_LITTLE];
    rt_uint8_t ring_now = finger_pressed(packet, FINGER_RING);
    rt_uint8_t little_now = packet->pressure_mv[FINGER_LITTLE] >= IMU_TOGGLE_PRESS_MV;
    rt_int8_t wheel_dir = little_now ? 1 : -1;
    rt_uint8_t acted = 0;

    if (!little->down && little_now && !ring_now)
    {
        little->down = 1;
        little->down_tick = rt_tick_get();
#if IMU_MOUSE_ENABLE
        s_imu_mouse_active = (rt_uint8_t)!s_imu_mouse_active;
        if (s_imu_mouse_active)
        {
            imu_arm_begin();
        }
        else
        {
            imu_mouse_stop();
        }
#endif
        acted = 1;
    }
    else if (little->down && packet->pressure_mv[FINGER_LITTLE] <= IMU_TOGGLE_RELEASE_MV)
    {
        little->down = 0;
        acted = 1;
    }

    if (!ring->down && ring_now)
    {
        ring->down = 1;
        ring->down_tick = rt_tick_get();
        ring->last_repeat_tick = ring->down_tick;
        mouse_wheel(hid, wheel_dir);
        acted = 1;
    }
    else if (ring->down && finger_released(packet, FINGER_RING))
    {
        ring->down = 0;
        acted = 1;
    }
    else if (ring->down &&
             elapsed_ms(ring->down_tick) >= PRESSURE_LONG_PRESS_MS &&
             elapsed_ms(ring->last_repeat_tick) >= PRESSURE_REPEAT_MS)
    {
        mouse_wheel(hid, wheel_dir);
        ring->last_repeat_tick = rt_tick_get();
        acted = 1;
    }

    return acted;
}

void pressure_gesture_init(void)
{
    rt_memset(s_fingers, 0, sizeof(s_fingers));
#if IMU_MOUSE_ENABLE
    s_imu_mouse_active = 1;
    s_imu_gravity_ready = 0;
    s_imu_arming = 1;
    s_imu_arm_samples = 0;
    s_imu_arm_gyro_sum[0] = 0;
    s_imu_arm_gyro_sum[1] = 0;
    s_imu_arm_gyro_sum[2] = 0;
    s_imu_gyro_bias_dps10[0] = 0;
    s_imu_gyro_bias_dps10[1] = 0;
    s_imu_gyro_bias_dps10[2] = 0;
    s_imu_cursor_mode = IMU_CURSOR_MODE_HORIZONTAL;
    s_imu_cursor_candidate = IMU_CURSOR_MODE_HORIZONTAL;
    s_imu_cursor_candidate_frames = 0;
    s_imu_status = IMU_STATUS_UNKNOWN;
    imu_motion_reset();
#if IMU_NEAI_OBSERVE_ENABLE
    s_neai_initialized = 0;
    imu_neai_reset_window();
    imu_neai_init_once();
#endif
    imu_status_set(IMU_STATUS_ARMING);
#endif
}

rt_uint8_t pressure_gesture_process(rt_device_t hid, const mouse_packet_t *packet)
{
    rt_uint8_t acted = 0;

    if (hid == RT_NULL || packet == RT_NULL)
    {
        return 0;
    }

    acted |= handle_index(hid, packet, &s_fingers[FINGER_INDEX]);
    acted |= handle_middle(hid, packet, &s_fingers[FINGER_MIDDLE]);
    acted |= handle_ring_and_little(hid, packet);
#if IMU_MOUSE_ENABLE
    acted |= handle_imu_mouse(hid, packet);
#endif

    return acted;
}

void pressure_gesture_release(rt_device_t hid)
{
    rt_uint8_t i;

    usb_hid_mouse_release_all(hid);

    /* clear finger states without touching IMU mouse toggle or calibration */
    for (i = 0; i < MOUSE_PACKET_CHANNELS; i++)
    {
        s_fingers[i].down = 0;
        s_fingers[i].hold_active = 0;
    }
}
