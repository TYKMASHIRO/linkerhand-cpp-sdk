/**
 * @file LidGraspAction.h
 * @brief 水平盖拿捏动作库（针对 O6/L6 型号）
 *
 * 封装拇指 + 食指两指对夹水平盖的完整 5 步动作序列：
 *   1. 预张开  (pre_grasp) — 两指展开，准备接近目标
 *   2. 夹合    (pinch)     — 两指合拢夹住水平盖
 *   3. 保持    (hold)      — 维持夹持姿态（模拟抬起过程）
 *   4. 释放    (release)   — 两指张开放下目标
 *   5. 安全归位(safe_open) — 全手张开回到安全位
 *
 * 中/无名/小指在整个序列中保持轻度收拢，不参与夹持。
 *
 * 快速使用示例：
 * @code
 *   #include "LinkerHandApi.h"
 *   #include "LidGraspAction.h"
 *
 *   LinkerHandApi hand(LINKER_HAND::O6, HAND_TYPE::RIGHT, "can0", 1000000);
 *   LidGraspAction grasp(hand);
 *
 *   // 方式一：指定幅度和速度（使用默认其余参数）
 *   grasp.execute(0.8f, 90);
 *
 *   // 方式二：完整配置
 *   LidGraspAction::Config cfg;
 *   cfg.size          = 0.6f;   // 动作幅度 [0,1]，对应水平盖尺寸
 *   cfg.speed         = 120;    // 运动速度 [0,255]
 *   cfg.torque        = 150;    // 力矩限制 [0,255]
 *   cfg.stepDelayMs   = 800;    // 阶段间等待时间(ms)
 *   cfg.holdDurationMs = 2000;  // 保持夹持时间(ms)
 *   grasp.execute(cfg);
 *
 *   // 方式三：逐阶段调用
 *   grasp.preGrasp(0.8f, 90, 130);
 *   grasp.pinch   (0.8f, 90, 150);
 *   grasp.hold    (1500);
 *   grasp.release (0.8f, 90, 130);
 *   grasp.safeOpen(90,  130);
 * @endcode
 *
 * @note 本库仅依赖 LinkerHandApi，不修改任何已有源码。
 * @note 适配 O6/L6 型号（6 关节、6 维速度/力矩向量）。
 */

#pragma once

#include "LinkerHandApi.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>

/**
 * @class LidGraspAction
 * @brief 水平盖拿捏动作控制器
 *
 * 通过持有 LinkerHandApi 的引用来驱动机械手，不负责 API 的初始化和释放。
 */
class LidGraspAction {
public:
    // -------------------------------------------------------------------------
    // 配置结构体
    // -------------------------------------------------------------------------

    /**
     * @struct Config
     * @brief 动作参数配置
     */
    struct Config {
        /**
         * 动作幅度 [0.0, 1.0]
         *
         * - 0.0：最小开口（适合细小物体，预张开与夹合幅度均最小）
         * - 0.5：中等开口（适合普通水平盖）
         * - 1.0：最大开口（适合较大水平盖，两指完全展开后再夹合）
         *
         * 该参数同时缩放"预张开位"和"夹合位"，保持两者的相对比例不变。
         */
        float size = 0.8f;

        /**
         * 运动速度 [0, 255]
         *
         * 值越大运动越快，建议首次调试时使用 60~100 的低速段。
         * 速度设置会同时作用于全部 6 个关节通道。
         */
        uint8_t speed = 90;

        /**
         * 力矩限制 [0, 255]
         *
         * 值越大夹持力越强，过大可能损坏被夹物体。
         * 建议抓取脆弱目标时降低此值（如 80~120）。
         */
        uint8_t torque = 130;

        /**
         * 每个动作阶段之间的等待时间（毫秒）
         *
         * 动作执行需要机械时间，建议不低于 500ms。
         */
        int stepDelayMs = 1000;

        /**
         * 夹持保持阶段的持续时间（毫秒）
         *
         * 在第 3 步"保持"期间睡眠此时间，模拟机械臂完成抬起/移位操作的窗口期。
         */
        int holdDurationMs = 1000;
    };

    // -------------------------------------------------------------------------
    // 构造函数
    // -------------------------------------------------------------------------

    /**
     * @brief 构造函数
     * @param hand 已完成初始化的 LinkerHandApi 实例（外部拥有生命期）
     */
    explicit LidGraspAction(LinkerHandApi& hand) : hand_(hand) {}

    // -------------------------------------------------------------------------
    // 完整序列接口
    // -------------------------------------------------------------------------

    /**
     * @brief 执行完整的水平盖拿捏动作序列
     *
     * 按顺序执行 5 个阶段：预张开 → 夹合 → 保持 → 释放 → 安全归位。
     * 调用方阻塞直到序列完成。
     *
     * @param cfg 动作配置
     */
    void execute(const Config& cfg) {
        const float s = clamp01(cfg.size);
        applySpeedTorque(cfg.speed, cfg.torque);

        // 1. 预张开
        hand_.fingerMove(makePreGraspPose(s));
        sleepMs(cfg.stepDelayMs);

        // 2. 夹合
        hand_.fingerMove(makePinchPose(s));
        sleepMs(cfg.stepDelayMs);

        // 3. 保持（此时机械臂可执行抬起/移位）
        sleepMs(cfg.holdDurationMs);

        // 4. 释放
        hand_.fingerMove(makePreGraspPose(s));
        sleepMs(cfg.stepDelayMs);

        // 5. 安全归位
        hand_.fingerMove(SAFE_OPEN);
        sleepMs(cfg.stepDelayMs);
    }

    /**
     * @brief 便捷接口：仅指定动作幅度和速度，其余参数使用默认值
     *
     * @param size  动作幅度 [0.0, 1.0]
     * @param speed 运动速度 [0, 255]
     */
    void execute(float size, uint8_t speed) {
        Config cfg;
        cfg.size  = size;
        cfg.speed = speed;
        execute(cfg);
    }

    // -------------------------------------------------------------------------
    // 逐阶段接口（适合与外部状态机或机械臂控制器配合使用）
    // -------------------------------------------------------------------------

    /**
     * @brief 阶段 1：预张开
     *
     * 拇指 + 食指按 size 比例展开，其余三指保持轻度收拢。
     * 调用后建议等待足够时间让关节到位，再调用 pinch()。
     *
     * @param size   动作幅度 [0.0, 1.0]
     * @param speed  运动速度 [0, 255]
     * @param torque 力矩限制 [0, 255]
     */
    void preGrasp(float size, uint8_t speed, uint8_t torque) {
        applySpeedTorque(speed, torque);
        hand_.fingerMove(makePreGraspPose(clamp01(size)));
    }

    /**
     * @brief 阶段 2：夹合
     *
     * 拇指 + 食指合拢至与 size 对应的夹持位，夹住水平盖。
     *
     * @param size   目标幅度 [0.0, 1.0]，应与 preGrasp() 时一致
     * @param speed  运动速度 [0, 255]
     * @param torque 夹持力矩 [0, 255]，可适当大于 preGrasp 时的值
     */
    void pinch(float size, uint8_t speed, uint8_t torque) {
        applySpeedTorque(speed, torque);
        hand_.fingerMove(makePinchPose(clamp01(size)));
    }

    /**
     * @brief 阶段 3：保持夹持
     *
     * 阻塞等待指定时间，维持当前夹持姿态不变。
     * 期间机械臂可执行抬起、移位等操作。
     *
     * @param durationMs 保持时间（毫秒）
     */
    void hold(int durationMs) {
        sleepMs(durationMs);
    }

    /**
     * @brief 阶段 4：释放
     *
     * 两指回到预张开位，目标物体被放下。
     *
     * @param size   与夹合时一致的幅度 [0.0, 1.0]
     * @param speed  运动速度 [0, 255]
     * @param torque 力矩限制 [0, 255]
     */
    void release(float size, uint8_t speed, uint8_t torque) {
        applySpeedTorque(speed, torque);
        hand_.fingerMove(makePreGraspPose(clamp01(size)));
    }

    /**
     * @brief 阶段 5：安全归位
     *
     * 所有 6 个关节全部展开至安全张开位，清除残余紧张状态。
     *
     * @param speed  运动速度 [0, 255]
     * @param torque 力矩限制 [0, 255]
     */
    void safeOpen(uint8_t speed, uint8_t torque) {
        applySpeedTorque(speed, torque);
        hand_.fingerMove(SAFE_OPEN);
    }

    // -------------------------------------------------------------------------
    // 姿态查询（只读，不驱动关节）
    // -------------------------------------------------------------------------

    /** @brief 获取指定 size 下的预张开姿态向量（供外部调试或可视化） */
    std::vector<uint8_t> getPreGraspPose(float size) const {
        return makePreGraspPose(clamp01(size));
    }

    /** @brief 获取指定 size 下的夹合姿态向量（供外部调试或可视化） */
    std::vector<uint8_t> getPinchPose(float size) const {
        return makePinchPose(clamp01(size));
    }

private:
    LinkerHandApi& hand_;

    // =========================================================================
    // 关节姿态基准常量（O6/L6，6 维关节向量）
    //
    // 关节语义（基于 API-Reference.md 及 main.cpp 实测标注）：
    //   [0] 拇指弯曲     — 参与夹持
    //   [1] 拇指横摆     — 参与夹持（调整对掌角度）
    //   [2] 食指弯曲     — 参与夹持
    //   [3] 中指弯曲     — 固定收拢，不参与夹持
    //   [4] 无名指弯曲   — 固定收拢，不参与夹持
    //   [5] 小指弯曲     — 固定收拢，不参与夹持
    // =========================================================================

    static constexpr uint8_t IDLE = 20; // 非夹持手指的固定收拢值

    // 夹合位基准：size=0 时夹得最紧，size=1 时夹持最宽
    const std::vector<uint8_t> PINCH_MIN{120, 90,  80,  IDLE, IDLE, IDLE};
    const std::vector<uint8_t> PINCH_MAX{180, 140, 170, IDLE, IDLE, IDLE};

    // 预张开位基准：始终比对应 size 的夹合位开口更大，为合拢留余量
    const std::vector<uint8_t> PREGRASP_MIN{155, 115, 120, IDLE, IDLE, IDLE};
    const std::vector<uint8_t> PREGRASP_MAX{220, 170, 230, IDLE, IDLE, IDLE};

    // 安全归位：全手六指完全张开
    const std::vector<uint8_t> SAFE_OPEN{255, 255, 255, 255, 255, 255};

    // -------------------------------------------------------------------------
    // 私有辅助方法
    // -------------------------------------------------------------------------

    /** 根据 size [0,1] 插值生成预张开姿态 */
    std::vector<uint8_t> makePreGraspPose(float s) const {
        return lerpPose(PREGRASP_MIN, PREGRASP_MAX, s);
    }

    /** 根据 size [0,1] 插值生成夹合姿态 */
    std::vector<uint8_t> makePinchPose(float s) const {
        return lerpPose(PINCH_MIN, PINCH_MAX, s);
    }

    /**
     * @brief 在两个关节姿态向量之间线性插值
     * @param a  起始姿态（t=0）
     * @param b  终止姿态（t=1）
     * @param t  插值系数 [0, 1]
     * @return   插值结果，值域钳位至 [0, 255]
     */
    static std::vector<uint8_t> lerpPose(const std::vector<uint8_t>& a,
                                         const std::vector<uint8_t>& b,
                                         float t) {
        std::vector<uint8_t> out(a.size());
        for (size_t i = 0; i < a.size(); ++i) {
            const float v = static_cast<float>(a[i])
                          + t * (static_cast<float>(b[i]) - static_cast<float>(a[i]));
            out[i] = static_cast<uint8_t>(std::max(0.f, std::min(255.f, v)));
        }
        return out;
    }

    /**
     * @brief 构建 6 维统一值向量（O6/L6 速度/力矩需要 6 个通道）
     * @note  API 文档标注 setSpeed/setTorque 使用 5 元素，但 O6/L6 实测需 6 元素，
     *        与 main.cpp 中的写法保持一致。
     */
    static std::vector<uint8_t> uniform6(uint8_t val) {
        return std::vector<uint8_t>(6, val);
    }

    /** 一次性设置速度和力矩 */
    void applySpeedTorque(uint8_t spd, uint8_t trq) {
        hand_.setSpeed(uniform6(spd));
        hand_.setTorque(uniform6(trq));
    }

    /** 将浮点数钳位至 [0, 1] */
    static float clamp01(float v) {
        return v < 0.f ? 0.f : (v > 1.f ? 1.f : v);
    }

    /** 毫秒级阻塞睡眠 */
    static void sleepMs(int ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    }
};
