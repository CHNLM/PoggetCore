#pragma once
#include <string>

namespace MultiLanguage::McpPage {
enum class Text {
    Permissions, PermissionsHint, ServiceHint, ReadHint, WriteHint, PhysicalHint, ApproveHint,
    Running, Disabled, Retrying, Console, ConsoleHint, Start, Stop, Clear, Send, CopyConfig,
    Copied, BridgeMissing, StartFailed, SubmitFailed, InputHint, Started, Stopped, Colors,
    LocalHint, ApproveLabel, PhysicalLabel, ColorSaveFailed, ConnectionHint, CopyFailed,
    Busy, CommandHelp, InvalidCommand, Cancelled, RequestFailed, Copy, Paste, CommandGuide,
    SettingsTitle, ApprovalPolicy, ApprovalData, ApprovalWrite, ApprovalExternal, UnlimitedContext, UnlimitedHint, Count
};
inline const wchar_t* Get(Text text) {
    static const wchar_t* const strings[][3] = {
        { L"访问权限", L"Access permissions", L"存取權限" },
        { L"写入权限是实体操作和自动批准的前提", L"Write access is required for physical actions and auto-approval", L"寫入權限是實體操作及自動批准的前提" },
        { L"关闭后立即撤销访问", L"Turning off immediately revokes access", L"關閉後立即撤銷存取" },
        { L"查看收纳盒与文件信息", L"Inspect containers and files", L"檢視收納盒及檔案資訊" },
        { L"创建收纳盒、映射与修改布局", L"Create containers, map files and edit layouts", L"建立收納盒、映射及修改版面" },
        { L"移动原文件；删除进入回收站", L"Move original files; recycle deleted files", L"移動原檔案；刪除至資源回收筒" },
        { L"跳过已授权操作的逐次确认", L"Skip confirmations for permitted actions", L"略過已授權操作的逐次確認" },
        { L"服务运行中", L"Service running", L"服務執行中" },
        { L"服务已关闭", L"Service off", L"服務已關閉" },
        { L"服务连接恢复中…", L"Recovering service connection…", L"服務連線復原中…" },
        { L"终端", L"Terminal", L"終端" },
        { L"MCP 命令与调用记录", L"MCP commands and activity", L"MCP 指令與呼叫記錄" },
        { L"启动", L"Start", L"啟動" }, { L"停止", L"Stop", L"停止" },
        { L"清屏", L"Clear", L"清屏" }, { L"发送", L"Send", L"傳送" },
        { L"复制连接配置", L"Copy connection config", L"複製連線設定" },
        { L"连接配置已复制", L"Connection config copied", L"連線設定已複製" },
        { L"未找到 PoggetMcpBridge.exe，请检查安装目录", L"PoggetMcpBridge.exe is missing from the installation", L"找不到 PoggetMcpBridge.exe，請檢查安裝目錄" },
        { L"终端无法启动，Windows 错误：", L"Could not start terminal. Windows error: ", L"無法啟動終端，Windows 錯誤：" },
        { L"输入未发送：请先启动终端，或检查输入长度（最多 8192 字符）与队列", L"Input was not sent. Start the terminal or check the 8192-character limit and queue", L"輸入未傳送：請先啟動終端，或檢查輸入長度（最多 8192 字元）及佇列" },
        { L"输入命令或向正在运行的程序发送输入…", L"Enter a command or input for the running program…", L"輸入命令或向執行中的程式傳送輸入…" },
        { L"本地终端已启动", L"Local terminal started", L"本機終端已啟動" },
        { L"终端会话及其子进程已停止", L"Terminal session and its child processes stopped", L"終端工作階段及其子程式已停止" },
        { L"文字颜色", L"Text color", L"文字色彩" },
        { L"终端按当前用户权限执行，独立于 MCP 访问权限", L"Terminal runs as the current user, independently of MCP permissions", L"終端以目前使用者權限執行，獨立於 MCP 存取權限" },
        { L"自动批准", L"Automatic approval", L"自動批准" },
        { L"实体移动与删除", L"Physical move / delete", L"實體移動及刪除" },
        { L"颜色已应用，但无法保存至下次启动", L"Color applied; could not save it for the next launch", L"色彩已套用，但無法儲存至下次啟動" },
        { L"MCP 允许本机 Agent 与 Pogget 进行交互。请为 Agent 配置 stdio 进行连接：PoggetMcpBridge.exe", L"MCP lets local agents interact with Pogget. Configure your agent to connect over stdio: PoggetMcpBridge.exe", L"MCP 允許本機 Agent 與 Pogget 進行互動。請為 Agent 設定 stdio 進行連線：PoggetMcpBridge.exe" },
        { L"连接配置无法复制，请稍后重试", L"Could not copy the connection config. Try again shortly", L"無法複製連線設定，請稍後重試" },
        { L"上一条 MCP 命令仍在执行，请稍后回车重试", L"The previous MCP command is still running. Press Enter to retry later", L"上一條 MCP 指令仍在執行，請稍後按 Enter 重試" },
        { L"help  显示命令\nstatus  服务状态\nping  检查连接\ntools  列出工具\ncall <工具名> <JSON参数>  调用工具\nclear  清屏\n也可输入完整 JSON-RPC 请求。Enter 执行，Shift+Enter 换行，↑↓ 历史。", L"help  Show commands\nstatus  Service status\nping  Check connection\ntools  List tools\ncall <tool> <JSON arguments>  Invoke a tool\nclear  Clear transcript\nFull JSON-RPC requests are also supported. Enter submits, Shift+Enter adds a line, ↑↓ browses history.", L"help  顯示指令\nstatus  服務狀態\nping  檢查連線\ntools  列出工具\ncall <工具名> <JSON參數>  呼叫工具\nclear  清屏\n亦可輸入完整 JSON-RPC 請求。Enter 執行，Shift+Enter 換行，↑↓ 歷史。" },
        { L"无法识别 MCP 命令或参数；输入 help 查看用法", L"Unknown MCP command or invalid arguments. Enter help for usage", L"無法識別 MCP 指令或參數；輸入 help 查看用法" },
        { L"权限或服务状态已变更，本次命令已取消", L"Permissions or service state changed; command cancelled", L"權限或服務狀態已變更，本次指令已取消" },
        { L"MCP 命令执行失败", L"MCP command failed", L"MCP 指令執行失敗" },
        { L"复制", L"Copy", L"複製" },
        { L"粘贴", L"Paste", L"貼上" },
        { L"命令帮助", L"Command help", L"指令說明" },
        { L"MCP 与权限", L"MCP & permissions", L"MCP 與權限" },
        { L"批准政策", L"Approval policy", L"批准政策" },
        { L"访问数据", L"Access data", L"存取資料" },
        { L"写入和删除", L"Write and delete", L"寫入及刪除" },
        { L"外部命令", L"External commands", L"外部指令" },
        { L"不限制上下文长度", L"Unlimited context length", L"不限制上下文長度" },
        { L"可能增加耗时与费用，仍受模型服务限制", L"May increase time and cost; provider limits still apply", L"可能增加耗時及費用，仍受模型服務限制" }
    };
    static_assert(sizeof(strings) / sizeof(strings[0]) == static_cast<size_t>(Text::Count));
    const size_t language = g_CurrentLang == L"en-US" ? 1 : g_CurrentLang == L"zh-TW" ? 2 : 0;
    return strings[static_cast<size_t>(text)][language];
}
} // namespace MultiLanguage::McpPage
