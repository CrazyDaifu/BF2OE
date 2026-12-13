using System;using System.Drawing;using System.Windows.Forms;
namespace BF2Patcher {
 internal sealed class EquipmentDropParameterDialog:Form {
  public EquipmentDropParameterDialog(Settings settings){
   Text="真实装备掉落参数";Size=new Size(480,340);FormBorderStyle=FormBorderStyle.FixedDialog;StartPosition=FormStartPosition.CenterParent;MaximizeBox=MinimizeBox=false;
   var panel=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,Padding=new Padding(15),WrapContents=false};Controls.Add(panel);
   string[] labels={"重量","初始向上幅度","初始侧向幅度","翻滚倍率","物理时间（秒）","总保留时间（含物理阶段，秒）"};
   decimal[] min={1,0,0,1,.1m,.1m},max={30,6,2,6,60,300},steps={.5m,.1m,.1m,.25m,.1m,.1m};
   var values=new NumericUpDown[6];
   Action<Settings> load=s=>{int[] v={s.RealEquipmentDropMassMilli,s.RealEquipmentDropUpMilli,s.RealEquipmentDropSideMilli,s.RealEquipmentDropSpinGainMilli,s.RealEquipmentDropPhysicsDurationMs,s.RealEquipmentDropModelDurationMs};for(int i=0;i<6;i++)values[i].Value=v[i]/1000m;};
   for(int i=0;i<6;i++){values[i]=new ClickToEditNumericUpDown{Minimum=min[i],Maximum=max[i],DecimalPlaces=2,Increment=steps[i],Width=120};var row=new FlowLayoutPanel{AutoSize=true};row.Controls.Add(new Label{Text=labels[i],Width=280});row.Controls.Add(values[i]);panel.Controls.Add(row);}
   var motion=new CheckBox{Text="自然运动增强（仅死亡掉落）",AutoSize=true,Checked=settings.RealEquipmentDropMotionEnabled};panel.Controls.Add(motion);load(settings);
   var buttons=new FlowLayoutPanel{AutoSize=true};var reset=new Button{Text="默认值"};reset.Click+=(s,e)=>{load(new Settings());motion.Checked=new Settings().RealEquipmentDropMotionEnabled;};var ok=new Button{Text="确定"};ok.Click+=(s,e)=>{if(values[5].Value<values[4].Value){UiLanguage.MessageBox(this,"总保留时间不能短于物理时间。");return;}settings.RealEquipmentDropMassMilli=(int)(values[0].Value*1000);settings.RealEquipmentDropUpMilli=(int)(values[1].Value*1000);settings.RealEquipmentDropSideMilli=(int)(values[2].Value*1000);settings.RealEquipmentDropSpinGainMilli=(int)(values[3].Value*1000);settings.RealEquipmentDropPhysicsDurationMs=(int)(values[4].Value*1000);settings.RealEquipmentDropModelDurationMs=(int)(values[5].Value*1000);settings.RealEquipmentDropMotionEnabled=motion.Checked;DialogResult=DialogResult.OK;Close();};buttons.Controls.Add(reset);buttons.Controls.Add(ok);panel.Controls.Add(buttons);AcceptButton=ok;
  }
 }
}
