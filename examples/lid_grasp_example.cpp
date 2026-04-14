/**
 * @file lid_grasp_example.cpp
 * @brief LidGraspAction 库使用示例 —— 水平盖拿捏动作
 *
 * 演示三种调用方式：
 *   1. 快捷接口    execute(size, speed)
 *   2. 完整配置    execute(Config)
 *   3. 逐阶段控制  preGrasp / pinch / hold / release / safeOpen
 *
 * 编译方法（已添加至根目录 CMakeLists.txt 的 lid_grasp_example 目标后）：
 *   cd cmake-build-release && cmake .. && make lid_grasp_example
 *   ./lid_grasp_example
 *
 * 手动编译示例（Linux，假设 SDK 已安装到 /usr/local）：
 *   g++ -std=c++17 -O2 \
 *       -I/usr/local/include/linkerhand-cpp-sdk \
 *       -I../include \
 *       lid_grasp_example.cpp \
 *       -L/usr/local/lib/linkerhand-cpp-sdk/x86_64 \
 *       -llinkerhand_cpp_sdk -lpthread \
 *       -o lid_grasp_example
 */

#include "LinkerHandApi.h"
#include "LidGraspAction.h"
#include <chrono>
#include <iostream>
#include <thread>

// ---------------------------------------------------------------------------
// 辅助：打印当前关节状态
// ---------------------------------------------------------------------------
static void printState(LinkerHandApi& hand, const char* label) {
    auto state = hand.getState();
    std::cout << "[状态] " << label << ": [";
    for (size_t i = 0; i < state.size(); ++i) {
        if (i > 0) std::cout << ", ";
        std::cout << static_cast<int>(state[i]);
    }
    std::cout << "]" << std::endl;
}

// ---------------------------------------------------------------------------
// 辅助：打印姿态向量（用于预览，不驱动关节）
// ---------------------------------------------------------------------------
static void printPose(const std::vector<uint8_t>& pose, const char* label) {
    std::cout << "[姿态预览] " << label << ": [";
    for (size_t i = 0; i < pose.size(); ++i) {
        if (i > 0) std::cout << ", ";
        std::cout << static_cast<int>(pose[i]);
    }
    std::cout << "]" << std::endl;
}

int main() {
    // -----------------------------------------------------------------------
    // 初始化 API（O6 型号，右手，CAN0，波特率 1000000）
    // -----------------------------------------------------------------------
    LinkerHandApi hand(LINKER_HAND::O6, HAND_TYPE::RIGHT, "can0", 1000000);
    std::cout << "SDK 版本: " << hand.getVersion() << std::endl;

    LidGraspAction grasp(hand);

    // -----------------------------------------------------------------------
    // 预览姿态参数（不驱动关节，仅打印供调试）
    // -----------------------------------------------------------------------
    std::cout << "\n===== 姿态预览（size 梯度）=====" << std::endl;
    for (float s : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
        char label[64];
        std::snprintf(label, sizeof(label), "size=%.2f 预张开位", s);
        printPose(grasp.getPreGraspPose(s), label);

        std::snprintf(label, sizeof(label), "size=%.2f 夹合位  ", s);
        printPose(grasp.getPinchPose(s), label);
    }
    std::cout << std::endl;

    // -----------------------------------------------------------------------
    // 示例 1：快捷接口 execute(size, speed)
    // 适合快速验证参数效果
    // -----------------------------------------------------------------------
    std::cout << "===== 示例 1：快捷接口 =====" << std::endl;
    std::cout << "size=0.8（大盖子），speed=90" << std::endl;
    grasp.execute(0.8f, 90);
    printState(hand, "快捷接口完成后");

    std::this_thread::sleep_for(std::chrono::seconds(1));

    // -----------------------------------------------------------------------
    // 示例 2：完整 Config 配置
    // 适合精细调节所有参数
    // -----------------------------------------------------------------------
    std::cout << "\n===== 示例 2：完整 Config 配置 =====" << std::endl;
    {
        LidGraspAction::Config cfg;
        cfg.size           = 0.5f;   // 中等大小水平盖
        cfg.speed          = 120;    // 快速运动
        cfg.torque         = 150;    // 较大夹持力
        cfg.stepDelayMs    = 800;    // 阶段间等待 0.8 秒
        cfg.holdDurationMs = 2000;   // 夹持保持 2 秒（给机械臂操作时间）

        std::cout << "size=0.5，speed=120，torque=150，hold=2s" << std::endl;
        grasp.execute(cfg);
        printState(hand, "完整配置完成后");
    }

    std::this_thread::sleep_for(std::chrono::seconds(1));

    // -----------------------------------------------------------------------
    // 示例 3：逐阶段控制
    // 适合与外部状态机、机械臂控制器或传感器反馈配合使用
    // -----------------------------------------------------------------------
    std::cout << "\n===== 示例 3：逐阶段控制 =====" << std::endl;
    {
        constexpr float  SIZE   = 0.7f;
        constexpr uint8_t SPD   = 80;
        constexpr uint8_t TRQ   = 130;

        std::cout << "[阶段 1] 预张开" << std::endl;
        grasp.preGrasp(SIZE, SPD, TRQ);
        printState(hand, "预张开后");
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));

        std::cout << "[阶段 2] 夹合" << std::endl;
        grasp.pinch(SIZE, SPD, 160); // 夹合阶段用更大的力矩
        printState(hand, "夹合后");
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));

        std::cout << "[阶段 3] 保持 1.5 秒（机械臂可在此期间执行移位）" << std::endl;
        grasp.hold(1500);

        std::cout << "[阶段 4] 释放" << std::endl;
        grasp.release(SIZE, SPD, TRQ);
        printState(hand, "释放后");
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));

        std::cout << "[阶段 5] 安全归位" << std::endl;
        grasp.safeOpen(SPD, TRQ);
        printState(hand, "安全归位后");
    }

    std::cout << "\n全部示例执行完毕。" << std::endl;
    return 0;
}
