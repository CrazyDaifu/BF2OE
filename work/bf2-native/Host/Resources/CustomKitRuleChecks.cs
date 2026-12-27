using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace BF2Patcher {
    // Advisory only. Never import, compile or execute user code in the modifier.
    internal static class CustomKitRuleChecks {
        internal static string Review(CustomKitUnlockDocument document, bool english) {
            var messages = new List<string>();
            var effective = document.EffectivePythonRules().ToDictionary(r => r.Kind);
            foreach (var rule in document.GetPythonRules().Where(r => r.Enabled)) {
                var winner = effective[rule.Kind];
                if (winner.Id != rule.Id) {
                    messages.Add(rule.Name + (english ? " is overridden by " : " 被以下规则覆盖  ") + winner.Name);
                } else {
                    string result = Check(rule.ToProgression(), english);
                    if (result.Length != 0) messages.Add(rule.Name + "  " + result);
                }
            }
            return String.Join(Environment.NewLine, messages);
        }

        internal static string Check(CustomKitProgression rule, bool english) {
            try { rule.Validate(); }
            catch (InvalidDataException ex) { return english ? UiLanguage.Translate(ex.Message) : ex.Message; }
            string[] needed = rule.Mode == "access" ? new[]{"allow_loadout"} :
                new[]{"accept_kill", rule.Mode == "traveler" ? "traveler_trigger" : "unlock_level"};
            var found = new HashSet<string>();
            var brackets = new Stack<char>();
            var indents = new Stack<int>();
            indents.Push(0);
            bool block = false, continued = false;
            string quote = "", function = "";
            int line = 0, start = 0, indent = 0;
            var expression = new StringBuilder();
            foreach (var raw in rule.Script.TrimStart('\ufeff').Replace("\r\n","\n").Replace('\r','\n').Split('\n')) {
                ++line;
                string prefix = (english ? "Line " : "第 ") + line + (english ? "  " : " 行  ");
                if (!continued) {
                    string content = raw.TrimStart(' ', '\t');
                    if (content == "" || content.StartsWith("#")) continue;
                    start = line;
                    string spaces = raw.Substring(0, raw.Length - content.Length);
                    if (spaces.Contains('\t') && spaces.Contains(' '))
                        return prefix + (english ? "Mixed tabs and spaces in indentation." : "缩进混用了制表符和空格。");
                    indent = spaces.Replace("\t","        ").Length;
                    expression.Length = 0;
                }
                // Ignore comments and string contents, including multiline docstrings.
                for (int i = 0; i < raw.Length; i++) {
                    char c = raw[i];
                    if (quote.Length != 0) {
                        if (c == '\\') { i++; continue; }
                        if (c == quote[0] && (quote.Length == 1 || raw.IndexOf(quote,i,StringComparison.Ordinal) == i)) {
                            i += quote.Length - 1;
                            quote = "";
                        }
                        continue;
                    }
                    if (c == '#') break;
                    if (c == '\'' || c == '"') {
                        if (i > 0 && (raw[i-1]=='f'||raw[i-1]=='F') && (i==1||!Char.IsLetterOrDigit(raw[i-2])))
                            return prefix + (english ? "Use % formatting instead of Python 3 f-strings." : "不支持 Python 3 的 f 字符串，请改用 % 格式化。");
                        quote = i+2 < raw.Length && raw[i+1] == c && raw[i+2] == c ? new string(c,3) : c.ToString();
                        i += quote.Length - 1;
                        expression.Append("''");
                        continue;
                    }
                    if ("([{".IndexOf(c)>=0) brackets.Push(c);
                    int close = ")]}".IndexOf(c);
                    if (close >= 0 && (brackets.Count == 0 || brackets.Pop() != "([{"[close]))
                        return prefix + (english ? "Mismatched bracket." : "括号不匹配。");
                    expression.Append(c);
                }
                if (quote.Length == 1 && !raw.EndsWith("\\",StringComparison.Ordinal))
                    return prefix + (english ? "Unclosed string." : "字符串缺少结束引号。");
                continued = quote.Length != 0 || brackets.Count > 0 || expression.ToString().TrimEnd().EndsWith("\\", StringComparison.Ordinal);
                if (continued) { expression.Append(' '); continue; }

                prefix = (english ? "Line " : "第 ") + start + (english ? "  " : " 行  ");
                string code = expression.ToString().Trim();
                if (block && indent > indents.Peek()) indents.Push(indent);
                else {
                    while (indents.Peek() > indent) indents.Pop();
                    if (block || indents.Peek() != indent)
                        return prefix + (english ? "Check the indentation of this block." : "检查此处代码块的缩进。");
                }
                block = code.EndsWith(":",StringComparison.Ordinal);
                if (Regex.IsMatch(code, @"^(def|class|if|elif|else|for|while|try|except|finally)\b") && !code.Contains(':'))
                    return prefix + (english ? "Missing colon." : "语句末尾缺少冒号。");
                if (Regex.IsMatch(code, @"^(async\s+def|await\s|nonlocal\s)|^def\s+.*\)\s*->|:=|^def\s+\w+\s*\(\s*\w+\s*:"))
                    return prefix + (english ? "Python 3 syntax is not supported." : "不支持这种 Python 3 语法。");
                if (Regex.IsMatch(code, @"^(@|with\s)|\sif\s.+\selse\s|^except\s+\w+\s+as\s|\blevels\s*\.index\s*\("))
                    return prefix + (english ? "Not portable to Python 2.3. Use list(levels).index for tuple lookups." : "原版 Python 2.3 可能不兼容。元组查找请用 list(levels).index。");
                if (indent == 0) {
                    function = "";
                    var def = Regex.Match(code, @"^def\s+(\w+)\s*\(\s*[A-Za-z_]\w*\s*,?\s*\)\s*:");
                    if (def.Success && needed.Contains(def.Groups[1].Value)) {
                        function = def.Groups[1].Value;
                        if (!found.Add(function)) return prefix + (english ? "Duplicate callback " : "重复定义回调 ") + function;
                        code = code.Substring(def.Length).Trim();
                    }
                }
                if (function == "unlock_level" && Regex.IsMatch(code,@"^return\s+(True|False|None)$"))
                    return prefix + (english ? "Return a level from levels or a grant dictionary." : "请返回 levels 中的实际等级或授权字典。");
                if (function != "" && function != "unlock_level" && Regex.IsMatch(code,@"^return(\s+(None|[0-9]+))?$"))
                    return prefix + function + (english ? " must return True or False." : " 须返回 True 或 False。");
            }
            if (continued || block)
                return (english ? "Line " : "第 ") + start + (english ? "  Incomplete expression or empty block." : " 行  表达式未结束或代码块为空。");
            var missing = needed.Where(n => !found.Contains(n)).ToArray();
            return missing.Length == 0 ? "" : (english ? "No single-argument def found for " : "未找到单参数回调声明  ") + String.Join(", ", missing);
        }
    }
}
