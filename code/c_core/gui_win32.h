#ifndef GUI_WIN32_H
#define GUI_WIN32_H

/* ============================================================================
 * MazeLab Studio 原生桌面图形总界面 (Pure C11 + Win32 GDI 双缓冲矢量卡片渲染)
 *   - 零浏览器依赖（彻底摆脱 Edge/Chrome 拦截）
 *   - 零网络端口依赖（彻底摆脱防火墙与本地代理干扰）
 *   - 零第三方图形库安装依赖（仅使用 Windows 系统自带 gdi32 / comdlg32 / dwmapi，
 *     静态链接后单可执行文件可在任意 Windows 电脑直接运行）
 * ============================================================================ */

int launch_native_studio_gui(const char *project_root);

#endif /* GUI_WIN32_H */
