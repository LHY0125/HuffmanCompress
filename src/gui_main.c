#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <iup.h>
#include <windows.h> // 使用 Windows 线程 API
#include "../include/compress.h"

// 声明归档函数
extern int archiveFiles(const char *inputPath, const char *outputArchive, void (*progressCallback)(float, const char *));
extern int extractArchive(const char *inputArchive, const char *outputDir, void (*progressCallback)(float, const char *));

// 全局控件句柄
Ihandle *text_input_file, *text_output_file, *btn_browse_in, *btn_browse_out;
Ihandle *btn_compress, *btn_decompress, *progress_bar;
Ihandle *multitext_log;
Ihandle *toggle_encrypt, *text_password; // 加密控件

// 线程参数结构体
typedef struct
{
    char inputFile[1024];
    char outputFile[1024];
    int isCompress;     // 1 for compress, 0 for decompress
    char password[256]; // 密码
} ThreadParams;

/*
 * 辅助函数：追加日志到文本框 (线程安全版本，通过 IupPostMessage 或者简单地假设 IUP 线程安全不太行)
 * IUP 不是线程安全的，必须在主线程更新 UI。
 * 我们可以使用 IupPostMessage (IUP 3.28+), 或者简单的轮询/定时器。
 * 这里我们使用一种简单的技巧：工作线程更新全局变量，主线程定时器检查变量并更新 UI。
 * 或者使用 Windows 消息机制。
 * 为了简化，我们定义一个全局状态，由工作线程写入，主线程定时器读取。
 */

// 消息队列节点
typedef struct LogNode
{
    char msg[1024];
    struct LogNode *next;
} LogNode;

volatile float g_progress = 0.0f;
volatile int g_task_running = 0;
LogNode *g_log_head = NULL;
LogNode *g_log_tail = NULL;
CRITICAL_SECTION g_cs; // 临界区保护 g_progress 和 g_log_queue

// 进度回调函数 (在工作线程中被调用)
void progress_callback(float progress, const char *status)
{
    EnterCriticalSection(&g_cs);
    g_progress = progress;
    if (status)
    {
        LogNode *node = (LogNode *)malloc(sizeof(LogNode));
        if (node)
        {
            strncpy(node->msg, status, 1023);
            node->msg[1023] = '\0';
            node->next = NULL;
            if (g_log_tail)
            {
                g_log_tail->next = node;
                g_log_tail = node;
            }
            else
            {
                g_log_head = g_log_tail = node;
            }
        }
    }
    LeaveCriticalSection(&g_cs);
}

// 定时器回调：更新 UI (在主线程中运行)
int timer_cb(Ihandle *ih)
{
    (void)ih;

    // 始终处理日志，即使任务结束了，也要把剩余日志打印完
    char *msg_to_print = NULL;
    float current_prog;
    int is_running;
    int has_more = 1;

    while (has_more)
    {
        EnterCriticalSection(&g_cs);
        if (g_log_head)
        {
            LogNode *node = g_log_head;
            msg_to_print = (char *)malloc(1024);
            if (msg_to_print)
                strcpy(msg_to_print, node->msg);

            g_log_head = node->next;
            if (g_log_head == NULL)
            {
                g_log_tail = NULL;
            }
            free(node);
        }
        else
        {
            msg_to_print = NULL;
            has_more = 0;
        }
        current_prog = g_progress;
        is_running = g_task_running;
        LeaveCriticalSection(&g_cs);

        if (msg_to_print)
        {
            IupSetAttribute(multitext_log, "APPEND", msg_to_print);
            IupSetAttribute(multitext_log, "APPEND", "\n");
            IupSetAttribute(multitext_log, "SCROLLTO", "2147483647");
            free(msg_to_print);
        }
    }

    if (is_running)
    {
        IupSetfAttribute(progress_bar, "VALUE", "%.2f", current_prog);
    }
    else
    {
        // 任务结束，停止定时器
        IupSetAttribute(ih, "RUN", "NO");
        IupSetAttribute(btn_compress, "ACTIVE", "YES");
        IupSetAttribute(btn_decompress, "ACTIVE", "YES");
    }
    return IUP_DEFAULT;
}

// 工作线程函数
DWORD WINAPI work_thread(LPVOID lpParam)
{
    ThreadParams *params = (ThreadParams *)lpParam;

    // 如果密码为空，传入 NULL
    const char *pwd = (strlen(params->password) > 0) ? params->password : NULL;

    // 检查输入是否为文件夹
    DWORD attr = GetFileAttributesA(params->inputFile);
    int isDir = (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));

    if (params->isCompress)
    {
        if (isDir)
        {
            // 先归档
            char tempArchive[1024];
            sprintf(tempArchive, "%s.tar", params->inputFile);

            progress_callback(0.0, "正在打包文件夹...");
            if (!archiveFiles(params->inputFile, tempArchive, progress_callback))
            {
                progress_callback(0.0, "打包文件夹失败！");
                g_task_running = 0;
                free(params);
                return 0;
            }

            // 再压缩
            progress_callback(0.0, "打包完成，开始压缩...");
            compressFile(tempArchive, params->outputFile, progress_callback, pwd);

            // 删除临时归档文件
            remove(tempArchive);
        }
        else
        {
            compressFile(params->inputFile, params->outputFile, progress_callback, pwd);
        }
    }
    else
    {
        // 解压
        decompressFile(params->inputFile, params->outputFile, progress_callback, pwd);

        /*
         * 尝试解归档
         * 检查是否可以解包 (假设 extractArchive 会检查魔数，如果不是归档则返回 0)
         * 为了避免覆盖，我们解压到一个子目录
         */
        char outputDir[1024];
        sprintf(outputDir, "%s_extracted", params->outputFile);

        if (extractArchive(params->outputFile, outputDir, progress_callback))
        {
            progress_callback(1.0, "已自动解包归档内容");
        }
    }

    g_task_running = 0; // 标记任务结束
    free(params);
    return 0;
}

// 拖拽回调
int dropfiles_cb(Ihandle *ih, const char *filename, int num, int x, int y);

// 辅助函数：追加日志到文本框 (主线程用)
void append_log(const char *message)
{
    IupSetAttribute(multitext_log, "APPEND", message);
    IupSetAttribute(multitext_log, "APPEND", "\n");
    IupSetAttribute(multitext_log, "SCROLLTO", "2147483647");
}

// 启动任务辅助函数
void start_task(int isCompress)
{
    char *input = IupGetAttribute(text_input_file, "VALUE");
    char *output = IupGetAttribute(text_output_file, "VALUE");

    // 获取密码
    char password[256] = {0};
    if (IupGetInt(toggle_encrypt, "VALUE"))
    {
        char *p = IupGetAttribute(text_password, "VALUE");
        if (p)
            strncpy(password, p, 255);

        if (strlen(password) == 0)
        {
            IupMessage("提示", "请输入密码！");
            return;
        }
    }

    if (!input || strlen(input) == 0 || !output || strlen(output) == 0)
    {
        IupMessage("提示", "请先选择输入和输出文件！");
        return;
    }

    // 禁用按钮
    IupSetAttribute(btn_compress, "ACTIVE", "NO");
    IupSetAttribute(btn_decompress, "ACTIVE", "NO");

    // 初始化状态
    EnterCriticalSection(&g_cs);
    g_progress = 0.0f;
    g_task_running = 1;
    // 清空旧日志队列
    while (g_log_head)
    {
        LogNode *node = g_log_head;
        g_log_head = node->next;
        free(node);
    }
    g_log_tail = NULL;
    LeaveCriticalSection(&g_cs);

    IupSetAttribute(progress_bar, "VALUE", "0.0");

    IupSetAttribute(multitext_log, "APPEND", "------------------------------");
    if (isCompress)
    {
        if (strlen(password) > 0)
            append_log("开始加密压缩任务...");
        else
            append_log("开始普通压缩任务...");
    }
    else
    {
        if (strlen(password) > 0)
            append_log("开始解密解压任务...");
        else
            append_log("开始普通解压任务...");
    }

    // 创建线程参数
    ThreadParams *params = (ThreadParams *)malloc(sizeof(ThreadParams));
    strcpy(params->inputFile, input);
    strcpy(params->outputFile, output);
    strcpy(params->password, password);
    params->isCompress = isCompress;

    // 打印输入文件路径，用于调试
    char debugMsg[2048];
    sprintf(debugMsg, "Debug: 输入文件=%s", params->inputFile);
    append_log(debugMsg);

    // 创建线程
    HANDLE hThread = CreateThread(NULL, 0, work_thread, params, 0, NULL);
    if (hThread == NULL)
    {
        IupMessage("错误", "无法创建工作线程！");
        free(params);
        g_task_running = 0;
        IupSetAttribute(btn_compress, "ACTIVE", "YES");
        IupSetAttribute(btn_decompress, "ACTIVE", "YES");
        return;
    }
    CloseHandle(hThread); // 不需要等待线程结束

    // 启动定时器，每 100ms 更新一次 UI
    Ihandle *timer = IupTimer();
    IupSetCallback(timer, "ACTION_CB", (Icallback)timer_cb);
    IupSetAttribute(timer, "TIME", "100");
    IupSetAttribute(timer, "RUN", "YES");
}

// 加密复选框回调
int toggle_encrypt_action(Ihandle *self)
{
    int val = IupGetInt(self, "VALUE");
    IupSetAttribute(text_password, "ACTIVE", val ? "YES" : "NO");
    return IUP_DEFAULT;
}

// 拖拽回调
int dropfiles_cb(Ihandle *ih, const char *filename, int num, int x, int y)
{
    (void)ih;
    (void)num;
    (void)x;
    (void)y;
    if (filename)
    {
        IupSetAttribute(text_input_file, "VALUE", filename);

        // 自动生成输出文件名
        char out_name[1024];
        strcpy(out_name, filename);
        if (strstr(filename, ".huff"))
        {
            strcat(out_name, ".decoded");
            IupSetAttribute(multitext_log, "APPEND", "已检测到拖入文件：准备解压。\n");
        }
        else
        {
            strcat(out_name, ".huff");
            IupSetAttribute(multitext_log, "APPEND", "已检测到拖入文件：准备压缩。\n");
        }
        IupSetAttribute(text_output_file, "VALUE", out_name);
    }
    return IUP_DEFAULT;
}

// 选择输入文件回调
int btn_browse_in_action(Ihandle *self)
{
    (void)self;
    Ihandle *file_dlg = IupFileDlg();
    IupSetAttribute(file_dlg, "DIALOGTYPE", "OPEN");
    IupSetAttribute(file_dlg, "TITLE", "选择要处理的文件");

    IupPopup(file_dlg, IUP_CENTER, IUP_CENTER);

    if (IupGetInt(file_dlg, "STATUS") != -1)
    {
        char *filename = IupGetAttribute(file_dlg, "VALUE");
        IupSetAttribute(text_input_file, "VALUE", filename);

        char out_name[1024];
        strcpy(out_name, filename);
        if (strstr(filename, ".huff"))
        {
            strcat(out_name, ".decoded");
            append_log("已选择压缩文件，准备解压。");
        }
        else
        {
            strcat(out_name, ".huff");
            append_log("已选择原始文件，准备压缩。");
        }
        IupSetAttribute(text_output_file, "VALUE", out_name);
    }

    IupDestroy(file_dlg);
    return IUP_DEFAULT;
}

// 选择输出文件回调
int btn_browse_out_action(Ihandle *self)
{
    (void)self;
    Ihandle *file_dlg = IupFileDlg();
    IupSetAttribute(file_dlg, "DIALOGTYPE", "SAVE");
    IupSetAttribute(file_dlg, "TITLE", "保存输出文件");

    IupPopup(file_dlg, IUP_CENTER, IUP_CENTER);

    if (IupGetInt(file_dlg, "STATUS") != -1)
    {
        char *filename = IupGetAttribute(file_dlg, "VALUE");
        IupSetAttribute(text_output_file, "VALUE", filename);
    }

    IupDestroy(file_dlg);
    return IUP_DEFAULT;
}

// 压缩按钮回调
int btn_compress_action(Ihandle *self)
{
    (void)self;
    start_task(1);
    return IUP_DEFAULT;
}

// 解压按钮回调
int btn_decompress_action(Ihandle *self)
{
    (void)self;
    start_task(0);
    return IUP_DEFAULT;
}

int main(int argc, char **argv)
{
    IupOpen(&argc, &argv);
    IupSetGlobal("UTF8MODE", "YES");
    InitializeCriticalSection(&g_cs);

    // --- 1. 文件选择区域 ---
    Ihandle *lbl_in = IupLabel("输入文件:");
    IupSetAttribute(lbl_in, "FONT", "Segoe UI, 10");
    text_input_file = IupText(NULL);
    IupSetAttribute(text_input_file, "EXPAND", "HORIZONTAL");
    IupSetAttribute(text_input_file, "TIP", "选择要处理的源文件，支持拖拽");
    btn_browse_in = IupButton("浏览...", NULL);
    IupSetCallback(btn_browse_in, "ACTION", (Icallback)btn_browse_in_action);

    Ihandle *lbl_out = IupLabel("输出文件:");
    IupSetAttribute(lbl_out, "FONT", "Segoe UI, 10");
    text_output_file = IupText(NULL);
    IupSetAttribute(text_output_file, "EXPAND", "HORIZONTAL");
    IupSetAttribute(text_output_file, "TIP", "设置保存路径");
    btn_browse_out = IupButton("浏览...", NULL);
    IupSetCallback(btn_browse_out, "ACTION", (Icallback)btn_browse_out_action);

    Ihandle *hbox_in = IupHbox(lbl_in, text_input_file, btn_browse_in, NULL);
    IupSetAttribute(hbox_in, "ALIGNMENT", "ACENTER");
    IupSetAttribute(hbox_in, "GAP", "10");
    IupSetAttribute(hbox_in, "MARGIN", "0x0");

    Ihandle *hbox_out = IupHbox(lbl_out, text_output_file, btn_browse_out, NULL);
    IupSetAttribute(hbox_out, "ALIGNMENT", "ACENTER");
    IupSetAttribute(hbox_out, "GAP", "10");
    IupSetAttribute(hbox_out, "MARGIN", "0x0");

    Ihandle *vbox_files = IupVbox(hbox_in, hbox_out, NULL);
    IupSetAttribute(vbox_files, "GAP", "10");
    IupSetAttribute(vbox_files, "MARGIN", "10x10");

    Ihandle *frame_files = IupFrame(vbox_files);
    IupSetAttribute(frame_files, "TITLE", "文件设置");
    IupSetAttribute(frame_files, "FONT", "Segoe UI, Bold, 10");

    // --- 1.5 加密选项区域 ---
    toggle_encrypt = IupToggle("启用加密 (XOR)", NULL);
    IupSetCallback(toggle_encrypt, "ACTION", (Icallback)toggle_encrypt_action);
    IupSetAttribute(toggle_encrypt, "TIP", "使用简单的 XOR 算法加密压缩内容");

    Ihandle *lbl_pwd = IupLabel("密码:");
    text_password = IupText(NULL);
    IupSetAttribute(text_password, "PASSWORD", "YES");
    IupSetAttribute(text_password, "EXPAND", "HORIZONTAL");
    IupSetAttribute(text_password, "ACTIVE", "NO"); // 默认禁用
    IupSetAttribute(text_password, "TIP", "解压时需要输入相同密码");

    Ihandle *hbox_encrypt = IupHbox(toggle_encrypt, lbl_pwd, text_password, NULL);
    IupSetAttribute(hbox_encrypt, "ALIGNMENT", "ACENTER");
    IupSetAttribute(hbox_encrypt, "GAP", "10");
    IupSetAttribute(hbox_encrypt, "MARGIN", "10x5");

    // --- 2. 操作按钮区域 ---
    btn_compress = IupButton("压缩文件", NULL);
    IupSetAttribute(btn_compress, "SIZE", "80x25");
    IupSetAttribute(btn_compress, "FONT", "Segoe UI, Bold, 11");
    IupSetAttribute(btn_compress, "BGCOLOR", "200 220 255");
    IupSetCallback(btn_compress, "ACTION", (Icallback)btn_compress_action);

    btn_decompress = IupButton("解压文件", NULL);
    IupSetAttribute(btn_decompress, "SIZE", "80x25");
    IupSetAttribute(btn_decompress, "FONT", "Segoe UI, Bold, 11");
    IupSetAttribute(btn_decompress, "BGCOLOR", "220 255 220");
    IupSetCallback(btn_decompress, "ACTION", (Icallback)btn_decompress_action);

    Ihandle *hbox_btns = IupHbox(btn_compress, btn_decompress, NULL);
    IupSetAttribute(hbox_btns, "ALIGNMENT", "ACENTER");
    IupSetAttribute(hbox_btns, "GAP", "30");
    IupSetAttribute(hbox_btns, "MARGIN", "10x10");

    // --- 3. 进度与日志区域 ---
    progress_bar = IupProgressBar();
    IupSetAttribute(progress_bar, "EXPAND", "HORIZONTAL");
    IupSetAttribute(progress_bar, "SIZE", "x12");
    IupSetAttribute(progress_bar, "MIN", "0");
    IupSetAttribute(progress_bar, "MAX", "1");
    IupSetAttribute(progress_bar, "VALUE", "0.0");

    multitext_log = IupText(NULL);
    IupSetAttribute(multitext_log, "MULTILINE", "YES");
    IupSetAttribute(multitext_log, "READONLY", "YES");
    IupSetAttribute(multitext_log, "EXPAND", "YES");
    IupSetAttribute(multitext_log, "SIZE", "x80");
    IupSetAttribute(multitext_log, "FONT", "Consolas, 9");
    IupSetAttribute(multitext_log, "VALUE", "欢迎使用哈夫曼压缩工具 v3.0！\n支持拖拽文件，多线程处理不卡顿。\n");

    Ihandle *vbox_log = IupVbox(progress_bar, multitext_log, NULL);
    IupSetAttribute(vbox_log, "GAP", "5");
    IupSetAttribute(vbox_log, "MARGIN", "0x0");

    Ihandle *frame_log = IupFrame(vbox_log);
    IupSetAttribute(frame_log, "TITLE", "进度与日志");
    IupSetAttribute(frame_log, "FONT", "Segoe UI, Bold, 10");

    // --- 总布局 ---
    Ihandle *main_vbox = IupVbox(frame_files, hbox_encrypt, hbox_btns, frame_log, NULL);
    IupSetAttribute(main_vbox, "GAP", "15");
    IupSetAttribute(main_vbox, "MARGIN", "15x15");

    // 创建对话框
    Ihandle *dlg = IupDialog(main_vbox);
    IupSetAttribute(dlg, "TITLE", "哈夫曼压缩工具 v3.1");
    IupSetAttribute(dlg, "SIZE", "400x350"); // 增加高度以容纳加密选项
    IupSetAttribute(dlg, "MINBOX", "NO");

    // 启用拖拽支持
    IupSetCallback(dlg, "DROPFILES_CB", (Icallback)dropfiles_cb);

    // 显示对话框
    IupShowXY(dlg, IUP_CENTER, IUP_CENTER);

    // 进入主循环
    IupMainLoop();

    DeleteCriticalSection(&g_cs);
    IupClose();
    return EXIT_SUCCESS;
}