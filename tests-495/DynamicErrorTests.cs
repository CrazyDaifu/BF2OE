using System;
using System.IO;
using System.Text;

namespace BF2Patcher {
    public static class DynamicErrorTests {
        static int checks;
        static void Equal(string actual,string expected,string name) {
            if(!String.Equals(actual,expected,StringComparison.Ordinal))
                throw new Exception(name+" expected: "+expected+" actual: "+actual);
            checks++;
        }
        public static void Run() {
            UiLanguage.SetEnglish(true);
            Equal(UiLanguage.TranslateError("JSON成员名重复：中文/æ/键"),"Duplicate JSON member: 中文/æ/键","JSON key retained");
            Equal(UiLanguage.TranslateError("设置超出有效范围：lens.缩放"),"Setting is outside its valid range: lens.缩放","setting key retained");
            Equal(UiLanguage.TranslateError("解锁规则最多 32 条。"),"Unlock rules are limited to 32 entries.","count retained");
            Equal(UiLanguage.TranslateError("所选 BF2.exe 的版本资源为 1.4；仅支持战地2 1.5。"),"The selected BF2.exe reports version 1.4; only Battlefield 2 1.5 is supported.","version retained");
            Equal(UiLanguage.TranslateError("已载入 R166 的默认设置。点击应用后从内嵌原版重建。\r\nHUD 统一纠正组件待应用。"),"Loaded the default settings for R166. Apply to rebuild from the bundled original.\r\nThe HUD corrective components are pending application.","real inspection message and HUD status");
            Equal(UiLanguage.TranslateError("已核对当前实现及已保存的设置。\r\nHUD 修正关闭。"),"The current implementation and saved settings have been verified.\r\nHUD correction is off.","verified inspection and HUD status");
            const string path=@"G:\游戏\JSON成员名重复：键\BF2.exe";
            Equal(UiLanguage.TranslateError("文件超过受控读取上限："+path),"File exceeds the controlled read limit: "+path,"path is opaque");
            Equal(UiLanguage.TranslateError("烟雾资源状态未知：JSON成员名重复：中文"),"Smoke resource status is unknown: Duplicate JSON member: 中文","nested error");
            Equal(UiLanguage.TranslateError("未应用，目标文件未提交。 暂存新文件：文件超过受控读取上限："+path),"Not applied; target files were not committed. Staging new files: File exceeds the controlled read limit: "+path,"transaction failure keeps path");
            Equal(UiLanguage.TranslateError("JSON指数无效。"),"JSON exponent is invalid.","JSON error");
            Equal(UiLanguage.TranslateError("自定义外部错误：中文路径"),"自定义外部错误：中文路径","unknown errors preserved");
            try {
                StrictJson.Parse(Encoding.UTF8.GetBytes("{\"中文键\":1,\"中文键\":2}"),1024,3,true,32,256);
                throw new Exception("duplicate JSON key was accepted");
            } catch(InvalidDataException error) {
                Equal(UiLanguage.TranslateError(error.Message),"Duplicate JSON member: 中文键","actual duplicate key exception");
            }
            UiLanguage.SetEnglish(false);
            Equal(UiLanguage.TranslateError("JSON成员名重复：中文/æ/键"),"JSON成员名重复：中文/æ/键","Chinese unchanged");
            Console.WriteLine("DYNAMIC_ERROR_PASS checks="+checks);
        }
    }
}
