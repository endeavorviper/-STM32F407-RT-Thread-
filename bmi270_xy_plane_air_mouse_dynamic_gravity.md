# BMI270 局部 XY 平面空中鼠标 —— 动态重力补偿版

> 适用于手腕佩戴、允许缓慢翻转（roll/pitch）但主要做 XY 平面平动的场景。
> 核心改进：用 gyro + acc 互补滤波实时跟踪重力方向，替代静态标定。

---

## 1. 问题分析

当传感器佩戴在手腕上时，即使操作意图是"只平动"，手腕的**自然翻转**（roll/pitch）仍会导致重力在传感器 XY 平面上的投影实时变化。

**静态标定的失效原因：**

```
标定时: g_ref = [0.2, 0.1, 9.75]  (手腕某个姿态下的重力投影)

挥动中手腕翻转 20°:
    真实重力投影 → [1.5, -0.3, 9.65]
    仍用 g_ref 扣除 → 重力残差 [1.3, -0.4, -0.1] 被当作运动加速度
    → 虚假漂移, 积分后光标乱飞
```

**解决方案：**

> 用 **gyro 积分**跟踪重力方向的快速变化（响应手腕翻转），用 **acc 方向**在静止时做低频修正（抑制 gyro 零偏漂移）。这就是互补滤波的核心思想——gyro 负责高频动态，acc 负责低频稳态。

---

## 2. 物理模型

### 2.1 坐标系与变量

| 符号 | 含义 | 单位 |
|------|------|------|
| $\mathbf{a}_{\text{meas}}$ | BMI270 原始加速度（去零偏后） | m/s² |
| $\mathbf{g}(t)$ | 时变重力方向（传感器坐标系中的单位向量） | — |
| $|\mathbf{g}|$ | 重力大小（标定得到） | m/s² |
| $\boldsymbol{\omega}$ | 角速度向量（去零偏后） | rad/s |
| $\mathbf{a}_{\text{motion}}$ | 纯运动加速度 | m/s² |
| $\mathbf{v}$ | 局部 XY 平面速度 | m/s |
| $\mathbf{d}$ | 屏幕光标位置 | pixel |

### 2.2 核心公式

**Gyro 积分步（每帧执行，高频跟踪）：**

$$\Delta \mathbf{g} = s \cdot (\boldsymbol{\omega} \times \mathbf{g}) \cdot \Delta t,\quad s \in \{-1,+1\}$$

$$\mathbf{g}_{\text{gyro}} = \text{normalize}(\mathbf{g} + \Delta \mathbf{g})$$

> 物理意义：角速度 $\boldsymbol{\omega}$ 表示传感器坐标系的旋转，重力向量在该旋转下产生变化，用叉积近似小角度旋转。符号 $s$ 与 BMI270 轴向、驱动输出符号和坐标系约定有关，必须通过实物翻转测试确认：绕 X 轴缓慢抬起时，gyro 预测的 `g_vec` 应朝向加速度计测得的重力方向收敛。

**Acc 修正步（仅静止时执行，低频校正）：**

$$\mathbf{g}_{\text{acc}} = \text{normalize}(\mathbf{a}_{\text{meas}})$$

$$\mathbf{g}_{\text{new}} = (1 - \alpha) \cdot \mathbf{g}_{\text{gyro}} + \alpha \cdot \mathbf{g}_{\text{acc}}$$

$$\mathbf{g} = \text{normalize}(\mathbf{g}_{\text{new}})$$

> 物理意义：静止时加速度计读数方向 ≈ 真实重力方向，用来修正 gyro 积分累积的零偏误差。$\alpha$ 为互补滤波系数。

**运动中：不信任 acc，纯靠 gyro：**

$$\mathbf{g} = \mathbf{g}_{\text{gyro}}$$

> 原因：运动中的加速度计读数包含运动加速度，若此时用 acc 修正会把运动误判为重力方向变化。

**运动加速度提取（只取 XY）：**

$$\mathbf{a}_{\text{motion}} = \mathbf{a}_{\text{meas}} - \mathbf{g} \cdot |\mathbf{g}|$$

$$a_x^{\text{local}} = a_{\text{motion},x}, \quad a_y^{\text{local}} = a_{\text{motion},y}$$

**速率积分 + 阻尼（后续链路不变）：**

$$\mathbf{v}_{k+1} = \beta \cdot (\mathbf{v}_k + \mathbf{a}^{\text{local}} \cdot \Delta t)$$

$$\mathbf{d}_{k+1} = \mathbf{d}_k + K \cdot \mathbf{v}_{k+1} \cdot \Delta t$$

---

## 3. 算法架构

```
┌──────────────────────────────────────────────┐
│  输入: ax, ay, az (m/s²)                     │
│  输入: gx, gy, gz (rad/s)  ← 现在必须提供     │
└──────────────────────────────────────────────┘
                    │
                    ▼
┌──────────────────────────────────────────────┐
│  Step 1: 启动标定                             │
│  ──────────────────────────────────────────  │
│  静止时采集:                                  │
│    gyro_bias = mean(raw_gyro)                │
│    acc_bias = 0 或来自六面标定                 │
│    acc_mean = mean(raw_acc) * 9.80665        │
│    g_vec_0 = normalize(acc_mean)             │
│    |g| = ||acc_mean||                        │
└──────────────────────────────────────────────┘
                    │
                    ▼
┌──────────────────────────────────────────────┐
│  Step 2: 动态重力方向估计 (每帧)               │
│  ──────────────────────────────────────────  │
│                                               │
│  Gyro 步 (始终执行):                          │
│    delta_g = ±cross(ω, g_vec) * dt           │
│    g_gyro = normalize(g_vec + delta_g)       │
│                                               │
│  Acc 修正步 (仅静止时):                       │
│    g_acc = normalize(a_meas)                 │
│    g_vec = (1-α)*g_gyro + α*g_acc           │
│                                               │
│  运动中 (is_stationary=False):                │
│    g_vec = g_gyro                            │
└──────────────────────────────────────────────┘
                    │
                    ▼
┌──────────────────────────────────────────────┐
│  Step 3: 局部 XY 平面运动加速度提取            │
│  ──────────────────────────────────────────  │
│  g_proj = g_vec * |g|                        │
│  a_motion = a_meas - g_proj                  │
│  ax_local = a_motion[0]                      │
│  ay_local = a_motion[1]                      │
│  若 |a_motion.z| 或 |ω| 过大, 对输出降权/冻结   │
└──────────────────────────────────────────────┘
                    │
                    ▼
┌──────────────────────────────────────────────┐
│  Step 4: 速率积分 + 漂移抑制                   │
│  ──────────────────────────────────────────  │
│  v += a_local * dt                           │
│  v *= damping                                │
│  死区 + ZUPT                                 │
└──────────────────────────────────────────────┘
                    │
                    ▼
┌──────────────────────────────────────────────┐
│  Step 5: 屏幕映射                             │
│  ──────────────────────────────────────────  │
│  cursor += v * sensitivity * dt              │
└──────────────────────────────────────────────┘
```

---

## 4. 完整实现代码

```python
import numpy as np


class XYPlaneAirMouse:
    """
    局部 XY 平面空中鼠标 (动态重力补偿版)。

    适用于手腕佩戴场景，允许手腕缓慢翻转（roll/pitch），
    通过 gyro + acc 互补滤波实时跟踪重力方向变化。

    核心特点:
        - 无需完整 AHRS (不跟踪 yaw, 不维护四元数)
        - 只维护一个 3D 重力单位向量 g_vec
        - 运动中纯靠 gyro 积分, 静止时 acc 互补滤波修正
        - 计算量极低 (~35 次浮点/帧), 适合 MCU 实时运行

    坐标映射:
        - 传感器 X 轴 → 屏幕水平方向 (右为正)
        - 传感器 Y 轴 → 屏幕垂直方向 (上为正, 已做翻转)
    """

    def __init__(self, fs: int = 100, screen_w: int = 1920, screen_h: int = 1080):
        self.fs = fs
        self.dt = 1.0 / fs
        self.screen_w = screen_w
        self.screen_h = screen_h

        # ── 光标状态 ───────────────────────────
        self.cursor = np.array([screen_w / 2.0, screen_h / 2.0])
        self.v = np.array([0.0, 0.0])  # 局部 XY 速度 (m/s)

        # ── 动态重力方向 (单位向量, 传感器坐标系) ──
        # g_vec 是时变的, 每帧通过 gyro 积分 + acc 互补滤波更新
        self.g_vec = np.array([0.0, 0.0, 1.0])
        self.g_magnitude = 9.80665  # m/s², 标定时测定

        # ── 零偏 ───────────────────────────────
        # 单一静止姿态无法分离 accelerometer bias 和重力。
        # 因此 acc bias 默认为 0；只有完成六面标定后才填入非零值。
        self.ax_bias = 0.0
        self.ay_bias = 0.0
        self.az_bias = 0.0
        self.gx_bias = 0.0
        self.gy_bias = 0.0
        self.gz_bias = 0.0

        # ── 互补滤波参数 ───────────────────────
        # alpha: acc 修正权重 (仅静止时生效)
        # 越大 → 修正越快, 但运动中若误判静止会更易被运动加速度污染
        # 越小 → 更信任 gyro, 更鲁棒, 但 gyro 零偏导致重力方向慢漂
        self.gravity_alpha = 0.03

        # ── 漂移抑制 (速率控制链路) ────────────
        self.damping = 0.85          # 速度阻尼系数
        self.v_dead = 0.01           # m/s, 速度死区

        # ── 静止检测 (ZUPT) ────────────────────
        # 注意: 手腕佩戴时允许缓慢翻转, 角速度阈值适当放宽
        self.zupt_a_thresh = 0.25    # m/s², 加速度偏离重力阈值
        self.zupt_g_thresh = 0.20    # rad/s (~11.5°/s), 角速度阈值
        self.stationary_buf_size = 4
        self.stationary_count = 0
        self.a_buf = []
        self.g_buf = []

        # ── 光标灵敏度 ─────────────────────────
        self.sensitivity = 1500      # pixels / (m/s)

        # ── 状态 ───────────────────────────────
        self.is_calibrated = False

    # ═══════════════════════════════════════════
    # 启动标定
    # ═══════════════════════════════════════════
    def calibrate(self, samples: list):
        """
        标定: 用户以最终握持姿态静止不动, 采集 1-2 秒数据。

        Args:
            samples: list of (ax, ay, az, gx, gy, gz)
                     单位: g (加速度), dps (陀螺仪)
        """
        n = len(samples)
        if n < 20:
            raise ValueError("标定样本不足, 至少采集 20 帧")

        ax_arr = np.array([s[0] for s in samples])
        ay_arr = np.array([s[1] for s in samples])
        az_arr = np.array([s[2] for s in samples])
        gx_arr = np.array([s[3] for s in samples])
        gy_arr = np.array([s[4] for s in samples])
        gz_arr = np.array([s[5] for s in samples])

        # 单姿态静止均值包含重力, 不能当作 accelerometer bias。
        # 如需 acc bias, 请使用六面标定结果覆盖这三个值。
        self.ax_bias = 0.0
        self.ay_bias = 0.0
        self.az_bias = 0.0
        self.gx_bias = float(np.mean(gx_arr))
        self.gy_bias = float(np.mean(gy_arr))
        self.gz_bias = float(np.mean(gz_arr))

        # 初始重力方向 = 静止时加速度方向。
        # 注意: 这里不能减去单姿态 acc 均值, 否则 g_vec 和 |g| 会接近 0。
        a_mean = np.array([
            np.mean(ax_arr) - self.ax_bias,
            np.mean(ay_arr) - self.ay_bias,
            np.mean(az_arr) - self.az_bias
        ]) * 9.80665
        self.g_magnitude = np.linalg.norm(a_mean)
        self.g_vec = a_mean / (self.g_magnitude + 1e-8)

        self.is_calibrated = True

        print(f"[标定完成] 样本数: {n}")
        print(f"           初始重力方向 g_vec: {self.g_vec}")
        print(f"           重力大小 |g|: {self.g_magnitude:.3f} m/s²")
        print(f"           零偏: a=({self.ax_bias:.4f},{self.ay_bias:.4f},{self.az_bias:.4f}) g")
        print(f"                g=({self.gx_bias:.2f},{self.gy_bias:.2f},{self.gz_bias:.2f}) dps")

    # ═══════════════════════════════════════════
    # 核心: 动态重力方向估计
    # ═══════════════════════════════════════════
    def _update_gravity(self, gx: float, gy: float, gz: float,
                        ax: float, ay: float, az: float,
                        is_stationary: bool):
        """
        互补滤波重力方向跟踪。

        原理:
            Gyro 步 (始终执行):
                角速度 ω 表示坐标系的旋转,
                重力向量 g 在该旋转下的变化: Δg = (ω × g) * dt
                小角度近似下, g_gyro = normalize(g + Δg)

            Acc 步 (仅静止时):
                静止时 a_meas ≈ 重力, 故 g_acc = normalize(a_meas)
                互补滤波: g = (1-α) * g_gyro + α * g_acc

            运动中:
                a_meas 含运动加速度, 不可信, g = g_gyro
        """
        omega = np.array([gx, gy, gz])

        # --- Gyro 积分步: 用角速度叉积旋转重力向量 ---
        # gyro_sign 需要通过实物翻转测试确认。
        # 若绕 X/Y 轴缓慢翻转时 g_vec 与 acc 方向相反, 改成 -1。
        gyro_sign = 1.0
        # delta_g 方向垂直于 ω 和 g, 大小 = |ω||g|sinθ * dt
        delta_g = gyro_sign * np.cross(omega, self.g_vec) * self.dt
        g_gyro = self.g_vec + delta_g
        g_gyro = g_gyro / (np.linalg.norm(g_gyro) + 1e-8)

        if is_stationary:
            # --- Acc 修正步: 静止时加速度方向 ≈ 重力方向 ---
            a_meas = np.array([ax, ay, az])
            a_norm = np.linalg.norm(a_meas)
            if a_norm > 0.5:  # 避免除零或异常值
                g_acc = a_meas / a_norm
                # 互补滤波: 融合 gyro 预测和 acc 测量
                g_new = (1 - self.gravity_alpha) * g_gyro + self.gravity_alpha * g_acc
                self.g_vec = g_new / (np.linalg.norm(g_new) + 1e-8)
            else:
                self.g_vec = g_gyro
        else:
            # --- 运动中: 加速度含运动分量, 不信任 acc ---
            self.g_vec = g_gyro

    # ═══════════════════════════════════════════
    # 主更新循环
    # ═══════════════════════════════════════════
    def update(self,
               ax_raw: float, ay_raw: float, az_raw: float,
               gx_raw_dps: float, gy_raw_dps: float, gz_raw_dps: float):
        """
        主更新循环。

        Args:
            ax_raw, ay_raw, az_raw: BMI270 原始加速度值, 单位 g
            gx_raw_dps, gy_raw_dps, gz_raw_dps: BMI270 原始角速度, 单位 dps

        Returns:
            [cursor_x, cursor_y]: 屏幕光标坐标
        """
        assert self.is_calibrated, "必须先调用 calibrate()"

        # ── 单位转换 & 去零偏 ──
        ax = (ax_raw - self.ax_bias) * 9.80665
        ay = (ay_raw - self.ay_bias) * 9.80665
        az = (az_raw - self.az_bias) * 9.80665

        gx = np.radians(gx_raw_dps - self.gx_bias)
        gy = np.radians(gy_raw_dps - self.gy_bias)
        gz = np.radians(gz_raw_dps - self.gz_bias)

        a = np.array([ax, ay, az])

        # ── Step 1: 静止检测 ──
        is_stationary = self._is_stationary(a, gx, gy, gz)

        # ── Step 2: 动态重力方向估计 (核心改进) ──
        self._update_gravity(gx, gy, gz, ax, ay, az, is_stationary)

        # ── Step 3: 提取局部 XY 平面运动加速度 ──
        # 重力加速度向量 = 方向 × 大小
        g_acc = self.g_vec * self.g_magnitude
        a_motion = a - g_acc

        ax_m = a_motion[0]  # 只取 XY 分量
        ay_m = a_motion[1]

        # ── Step 4: 速率积分 + 漂移抑制 ──
        self.v[0] += ax_m * self.dt
        self.v[1] += ay_m * self.dt

        # 4.1 速度阻尼 (最关键!)
        self.v *= self.damping

        # 4.2 ZUPT: 连续静止 → 速度归零
        if is_stationary and self.stationary_count >= self.stationary_buf_size:
            self.v[:] = 0.0

        # 4.3 死区: 微小残余速度归零
        if abs(self.v[0]) < self.v_dead:
            self.v[0] = 0.0
        if abs(self.v[1]) < self.v_dead:
            self.v[1] = 0.0

        # ── Step 5: 屏幕映射 (速率控制) ──
        dx = self.v[0] * self.sensitivity * self.dt
        dy = self.v[1] * self.sensitivity * self.dt

        # Y 轴翻转: 传感器 Y 正方向 → 屏幕向上
        self.cursor[0] += dx
        self.cursor[1] -= dy

        # 边界钳制
        self.cursor[0] = np.clip(self.cursor[0], 0, self.screen_w)
        self.cursor[1] = np.clip(self.cursor[1], 0, self.screen_h)

        return self.cursor.copy()

    def _is_stationary(self, a, gx, gy, gz):
        """
        静止检测。

        手腕佩戴场景的特殊性:
            - 允许缓慢翻转 (roll/pitch), 故角速度阈值适当放宽
            - 不允许快速甩动 (即不允许平动)
            - 核心判据: 加速度模接近重力 且 加速度方差小 且 角速度总体不大
        """
        self.a_buf.append(a.copy())
        self.g_buf.append(np.array([gx, gy, gz]))
        if len(self.a_buf) > self.stationary_buf_size:
            self.a_buf.pop(0)
            self.g_buf.pop(0)

        if len(self.a_buf) < self.stationary_buf_size:
            self.stationary_count = 0
            return False

        # 条件 1: 加速度模接近重力 (无额外运动加速度)
        a_mag = np.linalg.norm(np.mean(self.a_buf, axis=0))
        cond_a = abs(a_mag - self.g_magnitude) < self.zupt_a_thresh

        # 条件 2: 加速度方差小 (无平动振动)
        a_var = np.sum(np.var(self.a_buf, axis=0))
        cond_var = a_var < 0.15

        # 条件 3: 角速度总体较小
        # 注意: 这里不严格要求各轴为 0, 只要求整体运动强度低
        # 手腕缓慢翻转时 gyro 可能有 0.1~0.3 rad/s 的读数, 需容忍
        g_mag = np.linalg.norm(np.mean(self.g_buf, axis=0))
        cond_g = g_mag < self.zupt_g_thresh

        is_stationary = cond_a and cond_var and cond_g
        self.stationary_count = self.stationary_count + 1 if is_stationary else 0

        return is_stationary

    def reset(self, x=None, y=None):
        """重置光标位置"""
        self.v[:] = 0.0
        self.cursor[0] = x if x is not None else self.screen_w / 2
        self.cursor[1] = y if y is not None else self.screen_h / 2


# ═══════════════════════════════════════════════════════════
# 使用示例
# ═══════════════════════════════════════════════════════════
if __name__ == "__main__":
    mouse = XYPlaneAirMouse(fs=100, screen_w=1920, screen_h=1080)

    # 1. 标定: 手腕以自然握持姿态静止不动, 采集 1-2 秒
    calib_samples = []
    for _ in range(100):
        # ax, ay, az, gx, gy, gz = read_bmi270()
        # calib_samples.append((ax, ay, az, gx, gy, gz))
        pass

    # mouse.calibrate(calib_samples)

    # 2. 主循环
    # while True:
    #     ax, ay, az, gx, gy, gz = read_bmi270()
    #     cursor_x, cursor_y = mouse.update(ax, ay, az, gx, gy, gz)
    #     move_mouse_to(cursor_x, cursor_y)
```

---

## 5. 关键参数调优指南

| 参数 | 默认值 | 物理意义 | 调优方向 |
|------|--------|---------|---------|
| `gravity_alpha` | 0.03 | **互补滤波系数**，静止时 acc 对重力方向的修正权重 | **重力方向跟踪不准 (翻转后漂移不回正)** → 增大到 0.05~0.08；**运动中重力方向被运动加速度带偏** → 减小到 0.01~0.02 |
| `damping` | 0.85 | **速度阻尼系数**，每帧速度乘以此值后衰减 | **光标漂移严重** → 减小到 0.80~0.83；**挥动手感粘滞** → 增大到 0.88~0.92 |
| `v_dead` | 0.01 m/s | **速度死区**，低于此值的速度直接归零 | **手停后光标乱飘** → 增大到 0.015~0.02；**微动无响应** → 减小到 0.005~0.008 |
| `sensitivity` | 1500 | **光标灵敏度** (`pixels / (m/s)`) | **光标移动太慢** → 增大；**太灵敏抖动** → 减小 |
| `zupt_a_thresh` | 0.25 m/s² | 静止时允许的加速度偏离重力阈值 | **运动中误判为静止** → 减小到 0.15；**静止检测不灵敏** → 增大到 0.35 |
| `zupt_g_thresh` | 0.20 rad/s | 静止角速度上限 (~11.5°/s) | **手腕缓慢翻转被误判为运动** → 增大到 0.25~0.30；**对转动敏感** → 减小到 0.10~0.15 |

### 5.1 `gravity_alpha` 的物理意义

`gravity_alpha` 控制互补滤波中 acc 测量的信任程度：

- **值越大** (如 0.05~0.1)：静止时重力方向收敛更快，手腕翻转后静止能更快回正。但代价是：如果运动中误判为静止，运动加速度会把 `g_vec` 带偏。
- **值越小** (如 0.01~0.02)：更信任 gyro，运动中更鲁棒。但静止后重力方向收敛慢，gyro 零偏导致的慢漂需要更长时间修正。
- **推荐区间**：0.02~0.05，根据实际静止检测可靠性调整。

### 5.2 调优流程

1. **先做标定**：手腕自然握持，静止不动，采集 1-2 秒
2. **测试手腕翻转**：缓慢转动手腕（模拟自然使用），观察光标是否跟随手的平动而非手腕翻转漂移。如果翻转时光标乱动，增大 `gravity_alpha`
3. **观察静止行为**：手停后光标是否静止。如果还飘，增大 `v_dead` 或减小 `damping`
4. **挥动测试**：挥一下手，光标应跟随运动，停手后在 0.3~0.8 秒内自然停下来
5. **微调灵敏度**：调整 `sensitivity` 使挥动距离和光标移动距离匹配直觉

---

## 6. 算法正确性验证

### 6.1 场景 A：手腕缓慢翻转 30°

| 步骤 | 行为 |
|------|------|
| 翻转中 | Gyro 测到 ω ≈ [0.3, 0, 0] rad/s，`cross(ω, g_vec) * dt` 正确旋转了 `g_vec` |
| 重力扣除 | 用更新后的 `g_vec` 扣除重力，XY 投影反映真实重力变化 |
| 结果 | 仅手腕翻转（无平动）时，运动加速度 ≈ 0，光标不移动 |

### 6.2 场景 B：手腕翻转 + 同时平动

| 步骤 | 行为 |
|------|------|
| 翻转中 | `g_vec` 被 gyro 积分正确跟踪，重力方向实时更新 |
| 平动中 | `a_meas` 包含运动加速度 + 重力，`a_meas - g_vec * |g|` 正确分离出运动加速度 |
| Acc 修正 | 由于 `is_stationary=False`，acc 不参与修正，运动加速度不会污染 `g_vec` |
| 结果 | 光标只响应平动，不响应翻转 |

### 6.3 场景 C：翻转后静止垂手

| 步骤 | 行为 |
|------|------|
| 静止检测 | `is_stationary=True`，连续多帧满足阈值 |
| Acc 修正 | `g_acc = normalize(a_meas)` 指向新的真实重力方向 |
| 互补滤波 | `g_vec` 被缓慢拉向新的真实方向 |
| 结果 | 重力方向自适应更新，长期漂移被抑制 |

---

## 7. 与静态重力方案的对比

| 维度 | 静态重力方案 | 动态重力补偿方案 (本文) |
|------|------------|---------------------|
| 重力表示 | `g_ref` 标定后固定不变 | `g_vec` 每帧动态更新 |
| Gyro 用途 | 仅用于静止检测 | **用于重力方向旋转跟踪** + 静止检测 |
| Acc 用途 | 静止时慢更新 `g_ref` | **静止时互补滤波修正 `g_vec`** |
| 手腕翻转容忍 | ❌ 完全不支持，翻转即漂移 | ✅ 支持缓慢翻转 (roll/pitch) |
| 计算量 | ~20 次浮点/帧 | ~35 次浮点/帧 (增加 3D 叉积 + 归一化) |
| 状态维护 | 3 个标量 (g_ref_x, g_ref_y, g_ref_z) | 3 个向量 + 1 个标量 (`g_vec` + `\|g\|`) |
| 是否需要 yaw | 否 | 否 (不跟踪 yaw，只跟踪重力向量) |

---

## 8. BMI270 配置建议

```cpp
// 加速度计配置
acc_range  = BMI270_ACC_RANGE_4G;    // ±4g 量程 (手腕挥动可达 2-3g)
acc_odr    = BMI270_ODR_100HZ;       // 100 Hz
acc_bwp    = BMI270_ACC_BWP_NORMAL;  // 正常带宽

// 陀螺仪配置 (现在必须开启, 用于重力跟踪)
gyro_range = BMI270_GYRO_RANGE_500DPS;  // ±500 dps (手腕翻转不会太快)
gyro_odr   = BMI270_ODR_100HZ;
gyro_bwp   = BMI270_GYRO_BWP_NORMAL;
```

| 参数 | 建议值 | 理由 |
|------|--------|------|
| 加速度计量程 | ±4g | 手腕挥动加速度峰值可达 2-3g，±4g 不饱和且分辨率足够 |
| 加速度计 ODR | 100–200 Hz | 人手腕挥动主频 < 10Hz，100Hz 足够 |
| 陀螺仪量程 | ±250 或 ±500 dps | 手腕翻转角速度通常 < 200 dps，小量程降低噪声 |
| 陀螺仪 ODR | 100 Hz | 与加速度计同步，简化时序 |
| 低通滤波器 | 开启, ~20Hz BW | 滤除高频噪声，减少积分抖动 |

---

## 9. 局限性与边界

| 问题 | 根本原因 | 影响程度 | 缓解方法 |
|------|---------|---------|---------|
| **快速大角度翻转** | gyro 积分小角度近似在大角度下误差增大 | ⚠️ 中等 | 翻转速度控制在 < 90°/s；若频繁大角度翻转需升级为完整 AHRS |
| **长时间 gyro 零偏漂移** | BMI270 gyro 零偏随温度/时间变化 | ⚠️ 低 | `gravity_alpha` 静止修正 + 定期静止校正 |
| **运动中误判静止** | 振动/噪声导致静止检测阈值穿透 | ⚠️ 中等 | 增大 `stationary_buf_size` 要求连续多帧静止；调整阈值 |
| **Z 向甩动污染 XY 输出** | 手腕甩动时 `a_motion.z` 说明当前并非理想平面平动 | ⚠️ 中等 | 对输出降权、冻结，或快速增加速度阻尼 |
| **Yaw 旋转歧义** | 无磁力计，绕 Z 轴旋转不会改变重力方向 | ⚠️ 中等 | 本算法默认使用传感器自身 X/Y 作为屏幕映射；若要求屏幕方向长期稳定，需要限制佩戴姿态、提供置中动作或加入外部参考 |
| **无法感知匀速运动** | 匀速时加速度 ≈ 0，IMU 物理盲区 | ⚠️ 中等 | 速率控制模式下表现为"匀速滑行时无输入"，通常可接受 |

---

## 10. 后续改进方向

1. **自适应 `gravity_alpha`**：根据运动强度动态调整互补滤波系数，运动剧烈时降低 alpha，静止时提高 alpha
2. **按键"重新标定 / 置中"**：长时间使用后让用户一键重新标定零偏和光标归位
3. **动态灵敏度曲线**：根据加速度大小非线性映射灵敏度，类似游戏手柄摇杆曲线
4. **频域静止检测**：用加速度频谱特征替代简单阈值，更鲁棒地区分"静止"和"低频翻转"
5. **与光学/磁力计融合**：如需长时精准定位，可外接传感器做 9 轴融合

---

## 附录：符号速查表

| 符号 | 含义 | 典型值/单位 |
|------|------|------------|
| $\mathbf{g}(t)$ | 时变重力方向（传感器坐标系单位向量） | — |
| $|\mathbf{g}|$ | 重力大小 | ~9.80665 m/s² |
| $\boldsymbol{\omega}$ | 角速度向量（去零偏后） | rad/s |
| $\alpha$ | 互补滤波系数（acc 修正权重） | 0.02 ~ 0.05 |
| $\beta$ | 速度阻尼系数 | 0.80 ~ 0.92 |
| $K$ | 光标灵敏度 | ~1500 pixels/(m/s) |
| $\Delta t$ | 采样周期 | 0.01 s (100 Hz) |
| ZUPT | Zero Velocity Update | — |
