// Viewer for the embedded weapon guide and configuration examples.
using System;
using System.IO;
using System.Text;
using System.Drawing;
using System.Windows.Forms;
using System.Web.Script.Serialization;
namespace BF2Patcher {
 public sealed class TutorialValueHint {
  public string Key {get;set;}
  public string Text {get;set;}
  public string EnglishText {get;set;}
  public bool Required {get;set;}
 }
 public sealed class TutorialCode {
  public string Id {get;set;}
  public string Label {get;set;}
  public string Code {get;set;}
  public string EnglishCode {get;set;}
  public string FileName {get;set;}
  public TutorialValueHint[] ValueHints {get;set;}
  internal string LocalizedCode {get{return UiLanguage.IsEnglish&&!String.IsNullOrEmpty(EnglishCode)?EnglishCode:Code;}}
  public override string ToString(){return Label;}
 }
 internal sealed class TutorialForm : Form {
  readonly WebBrowser Browser=new WebBrowser();
  const string UnifiedResourceId="weapon-actions";
  static string GuideText(string chinese,string english){return UiLanguage.IsEnglish?english:chinese;}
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
   Text=GuideText("武器动作系统使用说明 | Esc 关闭","Weapon Action Guide | Esc to close");Font=new Font("Microsoft YaHei UI",9.5f);
   AutoScaleMode=AutoScaleMode.Dpi; MinimumSize=new Size(980,680); Size=new Size(1280,940);
   StartPosition=FormStartPosition.CenterScreen; WindowState=FormWindowState.Maximized; KeyPreview=true;
   bool english=UiLanguage.IsEnglish;
   string htmlResource=english?UnifiedResourceId+"-html-en":UnifiedResourceId+"-html";
   string htmlSource=Encoding.UTF8.GetString(Resource(htmlResource));
   var codeBlocks=LoadCodeBlocks();
   var mcx=FindCode(codeBlocks,"mcx");
   var blank=FindCode(codeBlocks,"blank");
   var top=new FlowLayoutPanel{Dock=DockStyle.Top,Height=42,Padding=new Padding(5),WrapContents=false};
   var close=new Button{Text=GuideText("关闭（Esc）","Close (Esc)"),Width=120,Height=30};
   var print=new Button{Text=GuideText("打印教程","Print guide"),Width=120,Height=30};
   top.Controls.Add(close);top.Controls.Add(print);
   var saveHtml=new Button{Text=GuideText("导出当前 HTML","Export HTML"),Width=140,Height=30};
   top.Controls.Add(saveHtml);
   saveHtml.Click+=(s,e)=>{
    string fileName=english?"BF2OE_Weapon_Action_Guide.html":"BF2OE_武器动作使用说明.html";
    using(var dialog=new SaveFileDialog{Filter="HTML (*.html)|*.html",FileName=fileName,DefaultExt="html",AddExtension=true})
     ExportText(this,dialog,htmlSource);
   };
   var preflight=new Button{Text=GuideText("配置离线预检","Offline config check"),Width=155,Height=30};top.Controls.Add(preflight);preflight.Click+=(s,e)=>CheckProfileDialog();
   var bar=new FlowLayoutPanel{Dock=DockStyle.Top,Height=42,Padding=new Padding(5),WrapContents=false};
   var viewSample=new Button{Name="viewMcxSample",Text=GuideText("查看 MCX 示例","View MCX example"),Width=135,Height=30};
   var copySample=new Button{Name="copyMcxSample",Text=GuideText("复制 MCX 示例","Copy MCX example"),Width=135,Height=30};
   var saveSample=new Button{Text=GuideText("导出 MCX INI","Export MCX INI"),Width=135,Height=30};
   var viewBlank=new Button{Name="viewBlankIniTemplate",Text=GuideText("空白 INI 模板","Blank INI template"),Width=135,Height=30};
   bar.Controls.AddRange(new Control[]{viewSample,copySample,saveSample,viewBlank});
   copySample.Click+=(s,e)=>{if(CopyCode(this,mcx.Code))copySample.Text=GuideText("已复制 MCX 示例","MCX example copied");};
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
   var dialog=new Form{Name="blankIniTemplate",Text=GuideText("空白 INI 模板","Blank INI template"),Size=new Size(850,650),MinimumSize=new Size(520,390),
    StartPosition=FormStartPosition.CenterParent,ShowInTaskbar=false,AutoScaleMode=AutoScaleMode.Dpi,Font=new Font("Microsoft YaHei UI",9.5f)};
   var layout=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=4,Padding=new Padding(10)};
   layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
   layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
   layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));
   layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
   var path=new Label{Name="blankIniPath",Text=GuideText(".ini 须与 .tweak 同名，放进武器目录的 BF2OE 子目录。",
    "Save the INI in the BF2OE subfolder with the same base name as the .tweak file."),
    AutoSize=true,ForeColor=Color.Firebrick};
   var note=new Label{Name="blankIniHint",Text=GuideText("各栏可留空。红色栏只在提示所列情况下必填。",
    "Values can be left blank. Red fields are required only in the cases shown."),
    AutoSize=true,Margin=new Padding(3,3,3,8)};
   var preview=new RichTextBox{Name="blankIniText",Dock=DockStyle.Fill,Multiline=true,ReadOnly=true,DetectUrls=false,
    ScrollBars=RichTextBoxScrollBars.Both,WordWrap=false,Font=new Font("Consolas",10f)};
   FillTemplatePreview(preview,template);
   var actions=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true,WrapContents=false,Margin=new Padding(0,6,0,0)};
   var copy=new Button{Name="copyBlankIni",Text=GuideText("复制全文","Copy all"),Width=110,Height=30};
   var save=new Button{Text=GuideText("导出 INI","Export INI"),Width=110,Height=30};
   var close=new Button{Text=GuideText("关闭（Esc）","Close (Esc)"),Width=110,Height=30,DialogResult=DialogResult.Cancel};
   var status=new Label{Name="blankIniStatus",AutoSize=true,Padding=new Padding(6,8,0,0)};
   copy.Click+=(s,e)=>{status.Text=CopyCode(dialog,template.LocalizedCode)?GuideText("已复制","Copied"):"";};
   save.Click+=(s,e)=>SaveProfile(dialog,template);
   actions.Controls.AddRange(new Control[]{copy,save,close,status});
   layout.Controls.Add(path,0,0);layout.Controls.Add(note,0,1);layout.Controls.Add(preview,0,2);layout.Controls.Add(actions,0,3);
   dialog.Controls.Add(layout);dialog.AcceptButton=copy;dialog.CancelButton=close;
   dialog.Shown+=(s,e)=>{preview.ScrollToCaret();copy.Select();};
   return dialog;
  }
  static void FillTemplatePreview(RichTextBox preview,TutorialCode template){
   var hints=template.ValueHints??new TutorialValueHint[0];
   using(var reader=new StringReader(template.LocalizedCode)){
    string line;
    while((line=reader.ReadLine())!=null){
     var hint=Array.Find(hints,item=>item.Key==line);
     int start=preview.TextLength;
     string displayHint=hint==null?"":"    "+GuideText(hint.Text,hint.EnglishText??hint.Text);
     preview.AppendText(line+displayHint+"\n");
     preview.Select(start,preview.TextLength-start);
     preview.SelectionColor=hint!=null&&hint.Required?Color.Firebrick:preview.ForeColor;
     preview.Select(preview.TextLength,0);
    }
   }
   preview.Select(0,0);
  }
  static bool CopyCode(IWin32Window owner,string code){
   try{Clipboard.SetText(code);return true;}
   catch(Exception ex){UiLanguage.MessageBox(owner,ex.Message,GuideText("复制失败","Could not copy"),MessageBoxButtons.OK,MessageBoxIcon.Error);return false;}
  }
  static void SaveProfile(IWin32Window owner,TutorialCode item){
   using(var dialog=new SaveFileDialog{Filter=GuideText("BF2OE 逐武器配置 (*.ini)|*.ini","BF2OE weapon configuration (*.ini)|*.ini"),FileName=item.FileName,
    DefaultExt="ini",AddExtension=true}){
    if(ExportText(owner,dialog,item.LocalizedCode))UiLanguage.MessageBox(owner,GuideText("已导出配置。"+LensEffectsDialog.WeaponProfileLocation,
     "Configuration exported. Place it in the weapon's BF2OE subfolder with the same base name as the .tweak file."));
   }
  }
  static bool ExportText(IWin32Window owner,SaveFileDialog dialog,string content){
   if(UiLanguage.ShowDialog(dialog,owner)!=DialogResult.OK)return false;
   try{
    File.WriteAllText(dialog.FileName,content,new UTF8Encoding(false));
    return true;
   }catch(Exception ex){
    if(!(ex is IOException||ex is UnauthorizedAccessException))throw;
    UiLanguage.MessageBox(owner,ex.Message,GuideText("导出未完成","Export did not complete"));
    return false;
   }
  }
  void CheckProfileDialog(){
   string profile,graph=null;
   using(var pick=new OpenFileDialog{
    Title=GuideText("选择武器配置（只读）","Select a weapon configuration (read-only)"),
    Filter=GuideText("BF2OE v2 配置 (*.ini)|*.ini","BF2OE v2 configuration (*.ini)|*.ini")
   }){
    if(UiLanguage.ShowDialog(pick,this)!=DialogResult.OK)return;
    profile=pick.FileName;
   }
   using(var pick=new OpenFileDialog{
    Title=GuideText("可选：选择实际源动画图；取消则仅检查配置/登记","Select an animation graph or cancel to check the configuration only"),
    Filter=GuideText("动画图 (*.inc)|*.inc|所有文件 (*.*)|*.*","Animation graph (*.inc)|*.inc|All files (*.*)|*.*")
   }){
    if(UiLanguage.ShowDialog(pick,this)==DialogResult.OK)graph=pick.FileName;
   }
   try{
    string report=ApplyService.CheckWeaponProfile(profile,graph);
    using(var dialog=new Form{Text=GuideText("配置离线预检（游戏绑定尚未测试）","Offline configuration check (game binding untested)"),
     Width=960,Height=650,StartPosition=FormStartPosition.CenterParent}){
     dialog.Controls.Add(new TextBox{Dock=DockStyle.Fill,Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Both,WordWrap=false,
      Font=new Font("Consolas",10),Text=report});
     UiLanguage.ShowDialog(dialog,this);
    }
   }catch(Exception ex){
    UiLanguage.MessageBox(this,ex.Message,GuideText("配置预检未完成","Configuration check did not complete"),MessageBoxButtons.OK,MessageBoxIcon.Error);
   }
  }

 }
}
