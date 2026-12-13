// Viewer for the embedded weapon guide and configuration examples.
using System;
using System.IO;
using System.Text;
using System.Drawing;
using System.Windows.Forms;
using System.Web.Script.Serialization;
namespace BF2Patcher {
 public sealed class TutorialValueHint {public string Key {get;set;} public string Text {get;set;} public bool Required {get;set;}}
 public sealed class TutorialCode {public string Id {get;set;} public string Label {get;set;} public string Code {get;set;} public string FileName {get;set;} public TutorialValueHint[] ValueHints {get;set;} public override string ToString(){return Label;}}
 internal sealed class TutorialForm : Form {
  readonly WebBrowser Browser=new WebBrowser();
  const string UnifiedResourceId="weapon-actions";
  static byte[] Resource(string name){
   using(var s=typeof(TutorialForm).Assembly.GetManifestResourceStream(name)){
    if(s==null)throw new InvalidDataException("教程资源缺失："+name);
    using(var m=new MemoryStream()){s.CopyTo(m);return m.ToArray();}
   }
  }
  static TutorialCode[] LoadCodeBlocks(){
   return new JavaScriptSerializer().Deserialize<TutorialCode[]>(Encoding.UTF8.GetString(Resource(UnifiedResourceId+"-codes")));
  }
  static TutorialCode FindCode(TutorialCode[] blocks,string id){
   var code=Array.Find(blocks,item=>item.Id==id);
   if(code==null||String.IsNullOrEmpty(code.Code)||String.IsNullOrEmpty(code.FileName))
    throw new InvalidDataException("教程配置缺失："+id);
   return code;
  }
  public static bool IsLocalPage(Uri url){return url!=null && url.Scheme=="about" && url.AbsolutePath=="blank";}
  internal TutorialForm(string section="start"){
   Text="武器动作系统使用说明 | Esc 关闭";Font=new Font("Microsoft YaHei UI",9.5f);
   AutoScaleMode=AutoScaleMode.Dpi; MinimumSize=new Size(980,680); Size=new Size(1280,940);
   StartPosition=FormStartPosition.CenterScreen; WindowState=FormWindowState.Maximized; KeyPreview=true;
   string htmlSource=Encoding.UTF8.GetString(Resource(UnifiedResourceId+"-html"));
   var codeBlocks=LoadCodeBlocks();
   var mcx=FindCode(codeBlocks,"mcx");
   var blank=FindCode(codeBlocks,"blank");
   var top=new FlowLayoutPanel{Dock=DockStyle.Top,Height=42,Padding=new Padding(5),WrapContents=false};
   var close=new Button{Text="关闭（Esc）",Width=120,Height=30};
   var print=new Button{Text="打印教程",Width=120,Height=30};
   top.Controls.Add(close);top.Controls.Add(print);
   var saveHtml=new Button{Text="导出当前 HTML",Width=140,Height=30};
   top.Controls.Add(saveHtml);
   saveHtml.Click+=(s,e)=>{
    using(var dialog=new SaveFileDialog{Filter="HTML (*.html)|*.html",FileName="BF2OE_武器动作使用说明.html",DefaultExt="html",AddExtension=true})
     ExportText(this,dialog,htmlSource);
   };
   var preflight=new Button{Text="配置离线预检",Width=155,Height=30};top.Controls.Add(preflight);preflight.Click+=(s,e)=>CheckProfileDialog();
   var bar=new FlowLayoutPanel{Dock=DockStyle.Top,Height=42,Padding=new Padding(5),WrapContents=false};
   var viewSample=new Button{Name="viewMcxSample",Text="查看 MCX 示例",Width=135,Height=30};
   var copySample=new Button{Name="copyMcxSample",Text="复制 MCX 示例",Width=135,Height=30};
   var saveSample=new Button{Text="导出 MCX INI",Width=135,Height=30};
   var viewBlank=new Button{Name="viewBlankIniTemplate",Text="空白 INI 模板",Width=135,Height=30};
   bar.Controls.AddRange(new Control[]{viewSample,copySample,saveSample,viewBlank});
   copySample.Click+=(s,e)=>{if(CopyCode(this,mcx.Code))copySample.Text="已复制 MCX 示例";};
   saveSample.Click+=(s,e)=>SaveProfile(this,mcx);
   viewBlank.Click+=(s,e)=>{using(var dialog=CreateBlankTemplate(blank))UiLanguage.ShowDialog(dialog,this);};
   Browser.Dock=DockStyle.Fill;Browser.ScriptErrorsSuppressed=true;Browser.AllowWebBrowserDrop=false;
   Browser.IsWebBrowserContextMenuEnabled=true;Browser.WebBrowserShortcutsEnabled=true;
   Browser.Navigating+=(s,e)=>{if(!IsLocalPage(e.Url))e.Cancel=true;};
   Browser.NewWindow+=(s,e)=>e.Cancel=true;
   string pendingSection=section;
   Action showSection=()=>{
    if(String.IsNullOrEmpty(pendingSection)||Browser.Document==null)return;
    var target=Browser.Document.GetElementById(pendingSection);
    if(target!=null){target.ScrollIntoView(true);pendingSection=null;}
   };
   Browser.DocumentCompleted+=(s,e)=>showSection();
   viewSample.Click+=(s,e)=>{pendingSection="mcx";showSection();};
   Browser.DocumentText=htmlSource;
   Controls.Add(Browser);Controls.Add(bar);Controls.Add(top);
   close.Click+=(s,e)=>Close();print.Click+=(s,e)=>Browser.ShowPrintDialog();
   KeyDown+=(s,e)=>{if(e.KeyCode==Keys.Escape){e.Handled=true;Close();}};
  }
  internal static Form CreateBlankTemplate(){return CreateBlankTemplate(FindCode(LoadCodeBlocks(),"blank"));}
  static Form CreateBlankTemplate(TutorialCode template){
   var dialog=new Form{Name="blankIniTemplate",Text="空白 INI 模板",Size=new Size(850,650),MinimumSize=new Size(520,390),
    StartPosition=FormStartPosition.CenterParent,ShowInTaskbar=false,AutoScaleMode=AutoScaleMode.Dpi,Font=new Font("Microsoft YaHei UI",9.5f)};
   var layout=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=4,Padding=new Padding(10)};
   layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
   layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
   layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));
   layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
   var path=new Label{Name="blankIniPath",Text=".ini 须与 .tweak 同名，放进武器目录的 BF2OE 子目录。",
    AutoSize=true,ForeColor=Color.Firebrick};
   var note=new Label{Name="blankIniHint",Text="各栏可留空。红色栏只在提示所列情况下必填。",
    AutoSize=true,Margin=new Padding(3,3,3,8)};
   var preview=new RichTextBox{Name="blankIniText",Dock=DockStyle.Fill,Multiline=true,ReadOnly=true,DetectUrls=false,
    ScrollBars=RichTextBoxScrollBars.Both,WordWrap=false,Font=new Font("Consolas",10f)};
   FillTemplatePreview(preview,template);
   var actions=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true,WrapContents=false,Margin=new Padding(0,6,0,0)};
   var copy=new Button{Name="copyBlankIni",Text="复制全文",Width=110,Height=30};
   var save=new Button{Text="导出 INI",Width=110,Height=30};
   var close=new Button{Text="关闭（Esc）",Width=110,Height=30,DialogResult=DialogResult.Cancel};
   var status=new Label{Name="blankIniStatus",AutoSize=true,Padding=new Padding(6,8,0,0)};
   copy.Click+=(s,e)=>{status.Text=CopyCode(dialog,template.Code)?"已复制":"";};
   save.Click+=(s,e)=>SaveProfile(dialog,template);
   actions.Controls.AddRange(new Control[]{copy,save,close,status});
   layout.Controls.Add(path,0,0);layout.Controls.Add(note,0,1);layout.Controls.Add(preview,0,2);layout.Controls.Add(actions,0,3);
   dialog.Controls.Add(layout);dialog.AcceptButton=copy;dialog.CancelButton=close;
   dialog.Shown+=(s,e)=>{preview.ScrollToCaret();copy.Select();};
   return dialog;
  }
  static void FillTemplatePreview(RichTextBox preview,TutorialCode template){
   var hints=template.ValueHints??new TutorialValueHint[0];
   using(var reader=new StringReader(template.Code)){
    string line;
    while((line=reader.ReadLine())!=null){
     var hint=Array.Find(hints,item=>item.Key==line);
     int start=preview.TextLength;
     preview.AppendText(line+(hint==null?"":"    "+hint.Text)+"\n");
     preview.Select(start,preview.TextLength-start);
     preview.SelectionColor=hint!=null&&hint.Required?Color.Firebrick:preview.ForeColor;
     preview.Select(preview.TextLength,0);
    }
   }
   preview.Select(0,0);
  }
  static bool CopyCode(IWin32Window owner,string code){
   try{Clipboard.SetText(code);return true;}
   catch(Exception ex){UiLanguage.MessageBox(owner,ex.Message,"复制失败",MessageBoxButtons.OK,MessageBoxIcon.Error);return false;}
  }
  static void SaveProfile(IWin32Window owner,TutorialCode item){
   using(var dialog=new SaveFileDialog{Filter="BF2OE 逐武器配置 (*.ini)|*.ini",FileName=item.FileName,
    DefaultExt="ini",AddExtension=true}){
    if(ExportText(owner,dialog,item.Code))UiLanguage.MessageBox(owner,"已导出配置。"+LensEffectsDialog.WeaponProfileLocation);
   }
  }
  static bool ExportText(IWin32Window owner,SaveFileDialog dialog,string content){
   if(UiLanguage.ShowDialog(dialog,owner)!=DialogResult.OK)return false;
   try{
    File.WriteAllText(dialog.FileName,content,new UTF8Encoding(false));
    return true;
   }catch(Exception ex){
    if(!(ex is IOException||ex is UnauthorizedAccessException))throw;
    UiLanguage.MessageBox(owner,ex.Message,"导出未完成");
    return false;
   }
  }
  void CheckProfileDialog(){
   string profile,graph=null;
   using(var pick=new OpenFileDialog{Title="选择武器配置（只读）",Filter="BF2OE v2 配置 (*.ini)|*.ini"}){if(UiLanguage.ShowDialog(pick,this)!=DialogResult.OK)return;profile=pick.FileName;}
   using(var pick=new OpenFileDialog{Title="可选：选择实际源动画图；取消则仅检查配置/登记",Filter="动画图 (*.inc)|*.inc|所有文件 (*.*)|*.*"}){if(UiLanguage.ShowDialog(pick,this)==DialogResult.OK)graph=pick.FileName;}
   try{string report=ApplyService.CheckWeaponProfile(profile,graph);using(var dialog=new Form{Text="配置离线预检（游戏绑定尚未测试）",Width=960,Height=650,StartPosition=FormStartPosition.CenterParent}){dialog.Controls.Add(new TextBox{Dock=DockStyle.Fill,Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Both,WordWrap=false,Font=new Font("Consolas",10),Text=report});UiLanguage.ShowDialog(dialog,this);}}
   catch(Exception ex){UiLanguage.MessageBox(this,ex.Message,"配置预检未完成",MessageBoxButtons.OK,MessageBoxIcon.Error);}
  }

 }
}
