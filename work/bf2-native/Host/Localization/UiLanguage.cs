using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Windows.Forms;

namespace BF2Patcher {
    // UI language is a host preference, independent of the settings written to BF2.exe.
    internal static class UiLanguage {
        sealed class Binding { internal string Source; internal bool Updating; }
        sealed class FormFonts { internal Font Original,English; }
        static readonly Dictionary<Control,Binding> bindings=new Dictionary<Control,Binding>();
        static readonly Dictionary<Form,FormFonts> formFonts=new Dictionary<Form,FormFonts>();
        static readonly HashSet<Control> observed=new HashSet<Control>();
        internal static readonly object LiteralText=new object();
        static bool english=ReadPreference();
        internal static bool IsEnglish { get { return english; } }
        static string PreferencePath {
            get {
                string test=Environment.GetEnvironmentVariable("BF2OE_LANGUAGE_PREFERENCE_FILE");
                return String.IsNullOrEmpty(test)?Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF2OE","language.txt"):test;
            }
        }
        static bool ReadPreference() {
            try { return String.Equals(File.ReadAllText(PreferencePath).Trim(),"en",StringComparison.OrdinalIgnoreCase); }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
        }
        internal static bool SetEnglish(bool value) {
            english=value;
            try {
                string path=PreferencePath;
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                File.WriteAllText(path,value?"en":"zh");
                return true;
            } catch (IOException) { return false; }
              catch (UnauthorizedAccessException) { return false; }
        }
        internal static string Translate(string source) { return english?EnglishText.Translate(source):source; }
        internal static string TranslateError(string source) { return english?DynamicErrors.Translate(source):source; }

        static void ApplyFormFont(Form form) {
            FormFonts fonts;
            if(!formFonts.TryGetValue(form,out fonts)) {
                Font original=form.Font;
                fonts=new FormFonts { Original=original,English=new Font(original.FontFamily,original.Size*0.9f,
                    original.Style,original.Unit,original.GdiCharSet,original.GdiVerticalFont) };
                formFonts.Add(form,fonts);
                form.Disposed+=(s,e)=> { formFonts.Remove(form); fonts.English.Dispose(); };
            }
            Font desired=english?fonts.English:fonts.Original;
            if(!Object.ReferenceEquals(form.Font,desired))form.Font=desired;
        }

        static bool IsDisplayText(Control control) {
            if(Object.ReferenceEquals(control.Tag,LiteralText))return false;
            return control is Form || control is Label || control is ButtonBase || control is GroupBox || control is TabPage ||
                (control is TextBox && ((TextBox)control).ReadOnly);
        }
        internal static void Bind(Control control) {
            if(!observed.Add(control))return;
            control.Disposed+=(s,e)=>observed.Remove(control);
            var form=control as Form;
            if(form!=null)ApplyFormFont(form);
            var combo=control as ComboBox;
            if(combo!=null && combo.DropDownStyle==ComboBoxStyle.DropDownList && combo.DrawMode==DrawMode.Normal) {
                combo.DrawMode=DrawMode.OwnerDrawFixed;
                combo.DrawItem+=(s,e)=> {
                    if(e.Index<0||e.Index>=combo.Items.Count)return;
                    e.DrawBackground();
                    string text=Translate(combo.GetItemText(combo.Items[e.Index]));
                    TextRenderer.DrawText(e.Graphics,text,e.Font,e.Bounds,e.ForeColor,TextFormatFlags.Left|TextFormatFlags.VerticalCenter|TextFormatFlags.EndEllipsis);
                    e.DrawFocusRectangle();
                };
                combo.DropDown+=(s,e)=> {
                    int width=combo.Width;
                    foreach(object item in combo.Items)width=Math.Max(width,TextRenderer.MeasureText(Translate(combo.GetItemText(item)),combo.Font).Width+SystemInformation.VerticalScrollBarWidth+12);
                    combo.DropDownWidth=width;
                };
            }
            if (IsDisplayText(control) && !bindings.ContainsKey(control)) {
                var binding=new Binding { Source=control.Text };
                bindings.Add(control,binding);
                control.TextChanged+=(s,e)=> {
                    if(binding.Updating)return;
                    binding.Source=control.Text;
                    Apply(control,binding);
                };
                control.Disposed+=(s,e)=>bindings.Remove(control);
                Apply(control,binding);
            }
            control.ControlAdded+=(s,e)=>Bind(e.Control);
            foreach(Control child in control.Controls)Bind(child);
        }
        static void Apply(Control control,Binding binding) {
            string translated=Translate(binding.Source);
            if(control.Text==translated)return;
            binding.Updating=true;
            try { control.Text=translated; }
            finally { binding.Updating=false; }
        }
        internal static void Refresh(Control root) {
            var form=root as Form;
            if(form!=null && formFonts.ContainsKey(form))ApplyFormFont(form);
            Binding binding;
            if(bindings.TryGetValue(root,out binding))Apply(root,binding);
            foreach(Control child in root.Controls)Refresh(child);
        }
        internal static DialogResult ShowDialog(Form form,IWin32Window owner) { Bind(form); return form.ShowDialog(owner); }
        internal static DialogResult ShowDialog(Form form) { Bind(form); return form.ShowDialog(); }
        static void LocalizeCommonDialog(CommonDialog dialog) {
            var file=dialog as FileDialog;
            if(file!=null) {
                file.Title=Translate(file.Title);
                string[] filter=file.Filter.Split('|');
                for(int i=0;i<filter.Length;i+=2)filter[i]=Translate(filter[i]);
                file.Filter=String.Join("|",filter);
            }
            var folder=dialog as FolderBrowserDialog;
            if(folder!=null)folder.Description=Translate(folder.Description);
        }
        internal static DialogResult ShowDialog(CommonDialog dialog,IWin32Window owner) { LocalizeCommonDialog(dialog); return dialog.ShowDialog(owner); }
        internal static DialogResult ShowDialog(CommonDialog dialog) { LocalizeCommonDialog(dialog); return dialog.ShowDialog(); }
        internal static DialogResult MessageBox(IWin32Window owner,string text) { return System.Windows.Forms.MessageBox.Show(owner,TranslateError(text)); }
        internal static DialogResult MessageBox(IWin32Window owner,string text,string caption) { return System.Windows.Forms.MessageBox.Show(owner,TranslateError(text),Translate(caption)); }
        internal static DialogResult MessageBox(IWin32Window owner,string text,string caption,MessageBoxButtons buttons,MessageBoxIcon icon) { return System.Windows.Forms.MessageBox.Show(owner,TranslateError(text),Translate(caption),buttons,icon); }
        internal static DialogResult MessageBox(IWin32Window owner,string text,string caption,MessageBoxButtons buttons,MessageBoxIcon icon,MessageBoxDefaultButton defaultButton) { return System.Windows.Forms.MessageBox.Show(owner,TranslateError(text),Translate(caption),buttons,icon,defaultButton); }
        internal static DialogResult MessageBox(string text,string caption,MessageBoxButtons buttons,MessageBoxIcon icon) { return System.Windows.Forms.MessageBox.Show(TranslateError(text),Translate(caption),buttons,icon); }
    }
}
