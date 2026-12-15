using System;using System.IO;using System.Windows.Forms;
namespace BF2Patcher {static class Program {
 [STAThread]static int Main(string[] args){
  if(args.Length>0&&args[0]=="--collect-motion"){
   MotionCliConsole.Prepare();string[] collectorArgs=new string[args.Length-1];Array.Copy(args,1,collectorArgs,0,collectorArgs.Length);return BF2MotionC3.MotionCollector.Run(collectorArgs);
  }
  try{
   bool fullscreen=args.Length>0&&args[0]=="--fullscreen-error";
   bool preview=args.Length==1&&args[0]=="--editor-preview";
   bool unlockPreview=args.Length==1&&args[0]=="--unlock-preview";
   bool startup=args.Length==2&&args[0]=="--startup-check";
   if(args.Length!=0&&!preview&&!unlockPreview&&!startup&&(!fullscreen||args.Length>2))throw new ArgumentException("可用参数：--fullscreen-error [游戏 EXE 路径]；--editor-preview；--unlock-preview。");
   var startupTiming=args.Length==0?new HostOperationTiming("startup"):null;
   Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
   if(preview){using(var editor=new CustomKitLayoutDialog(new Settings())){UiLanguage.Bind(editor);Application.Run(editor);}return 0;}
   if(unlockPreview){using(var editor=new CustomKitUnlockDialog(new Settings())){UiLanguage.Bind(editor);Application.Run(editor);}return 0;}
   string startupReport=null;
   using(var form=fullscreen||startup?new MainForm(FeatureEngine.Embedded(),fullscreen&&args.Length==2?args[1]:null):new MainForm(null,startupTiming)){
    if(fullscreen)form.Shown+=(s,e)=>{try{form.OpenFullscreenError();}catch(Exception ex){UiLanguage.MessageBox(form,ex.Message,"无法打开全屏报错",MessageBoxButtons.OK,MessageBoxIcon.Error);}};
    if(startup)form.Shown+=(s,e)=>{startupReport=PatchEngine.Serializer().Serialize(new{Status="PASS",Title=form.Text,MainWindowHandle=form.Handle.ToInt64(),IconPresent=form.Icon!=null,Width=form.Width,Height=form.Height,Executable=Application.ExecutablePath,Scope="Actual final-path Program.Main and MainForm; no game launch or writes"});form.BeginInvoke(new Action(()=>form.Close()));};
    Application.Run(form);
   }if(startup){if(startupReport==null)throw new InvalidOperationException("主界面未完成启动。");File.WriteAllText(args[1],startupReport);}return 0;
  }catch(Exception ex){UiLanguage.MessageBox(FailureHelp.Describe(ex,"启动修改器",null),"BF2 修改器",MessageBoxButtons.OK,MessageBoxIcon.Error);return 1;}
 }
}}
