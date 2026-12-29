using System; using System.Drawing; using System.Windows.Forms;
namespace BF2Patcher { internal sealed class GestureParameterDialog : Form {
 readonly NumericUpDown duration=Transition();
 readonly NumericUpDown enter=Transition();
 readonly NumericUpDown x=Axis(),y=Axis(),z=Axis();
 // Legacy Percent keys encode 10 ms ticks. Keep old overrides at their
 // original durations and expose milliseconds in both editors.
 internal static NumericUpDown Transition(){
  return new ClickToEditNumericUpDown{Minimum=0,Maximum=400,Increment=10,Width=110};
 }
 internal static int Ticks(NumericUpDown box){return (int)Math.Round(box.Value/10m,MidpointRounding.AwayFromZero);}
 internal static NumericUpDown Axis(){return new ClickToEditNumericUpDown{Minimum=-30,Maximum=30,DecimalPlaces=1,Increment=0.1m,Width=110};}
 public int EnterPercent {get{return Ticks(enter);}}
 public int ExitPercent {get{return Ticks(duration);}}
 public int XMm {get{return (int)(x.Value*10);}} public int YMm {get{return (int)(y.Value*10);}} public int ZMm {get{return (int)(z.Value*10);}}
 public GestureParameterDialog(int ms):this(20,ms,0,0,0){}
 public GestureParameterDialog(int ep,int ms,int xm,int ym,int zm,InstallationBinding installation=null){
 Text="手势过渡与位置 [实验性]";ClientSize=new Size(550,479);Font=new Font("Microsoft YaHei UI",10);StartPosition=FormStartPosition.CenterParent;FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=MinimizeBox=false;
 var panel=new FlowLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(14),FlowDirection=FlowDirection.TopDown,WrapContents=false};Controls.Add(panel);
 enter.Value=ep*10;duration.Value=ms*10;x.Value=xm/10m;y.Value=ym/10m;z.Value=zm/10m;
 Add(panel,"进入过渡（毫秒）",enter);Add(panel,"退出过渡（毫秒）",duration);Add(panel,"左右 X（+右 / −左，厘米）",x);Add(panel,"上下 Y（+上 / −下，厘米）",y);Add(panel,"前后 Z（+前 / −后，厘米）",z);
 panel.Controls.Add(new Label{Text="偏移只用于左手手势，0保持动作原位置。每轴范围±30厘米。\r\n以玩家视角为准：X正右负左，Y正上负下，Z正前负后。\r\n总长 1.4 秒。默认进入 200、退出 300 毫秒，按 10 毫秒取整。\r\n全局值需在主界面应用。恢复默认值不会清空独立设置。",Width=510,Height=96});
 var timing=new Label{Width=510,Height=29,Text=Timing(ep,ms)};
 enter.ValueChanged+=(s,e)=>timing.Text=Timing(EnterPercent,ExitPercent);
 duration.ValueChanged+=(s,e)=>timing.Text=Timing(EnterPercent,ExitPercent);
 panel.Controls.Add(timing);
 var perCommand=new Button{Text="指令与武器设置…",Width=224,Height=34,Enabled=installation!=null};
 perCommand.Click+=(s,e)=>GestureCommandDialog.Open(this,installation,new[]{EnterPercent,ExitPercent,XMm,YMm,ZMm});
 panel.Controls.Add(perCommand);
 var buttons=new FlowLayoutPanel{Width=475,Height=38};panel.Controls.Add(buttons);var reset=new Button{Text="恢复默认值",Width=125};reset.Click+=(s,e)=>{enter.Value=200;duration.Value=300;x.Value=y.Value=z.Value=0;};var ok=new Button{Text="确定",DialogResult=DialogResult.OK};var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel};buttons.Controls.Add(reset);buttons.Controls.Add(ok);buttons.Controls.Add(cancel);AcceptButton=ok;CancelButton=cancel;
 
 }
 internal static string Timing(int enter,int exit){
  return String.Format(UiLanguage.Translate("进入 {0} ms   ·   主体 {1} ms   ·   退出 {2} ms"),enter*10,1400-(enter+exit)*10,exit*10);
 }
 internal static void Add(FlowLayoutPanel panel,string label,Control input){var row=new FlowLayoutPanel{Width=510,Height=38,WrapContents=false};row.Controls.Add(new Label{Text=label,Width=260,Height=28,TextAlign=ContentAlignment.MiddleLeft});row.Controls.Add(input);panel.Controls.Add(row);}
}}

