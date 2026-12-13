using System;using System.Drawing;using System.Windows.Forms;
namespace BF2Patcher {internal sealed class AdsReloadParameterDialog:Form {
 readonly NumericUpDown[] boxes=new NumericUpDown[8];
 readonly CheckBox antiClipEnabled=new CheckBox{Name="antiClipEnabled",Text="防穿模补偿",AutoSize=true,Anchor=AnchorStyles.Left};
 public AdsReloadParameterDialog(Settings value){
 Text="ADS 换弹参数";Font=new Font("Microsoft YaHei UI",10);ClientSize=new Size(560,575);StartPosition=FormStartPosition.CenterParent;FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=MinimizeBox=false;
 var panel=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(14),ColumnCount=2,RowCount=11};panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,74));panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,26));Controls.Add(panel);
 for(int j=0;j<9;j++)panel.RowStyles.Add(new RowStyle(SizeType.Absolute,39));
 string[] labels={"平面摆动（%）","前后摆动（%）","轴向旋转保留（%）","轴向旋转上限（度）","补偿额外平面偏移上限（厘米）","补偿额外前后偏移上限（厘米）","换弹首尾衔接（ms）","补偿额外角度上限（度）"};
 decimal[] values={value.AdsReloadPlanePercent,value.AdsReloadDepthPercent,value.AdsReloadRollPercent,value.AdsReloadRollCapMilliDegrees/1000m,value.AdsReloadAntiClipPlaneMm/10m,value.AdsReloadAntiClipDepthMm/10m,value.AdsReloadBlendMs,value.AdsReloadAntiClipAngleCapMilliDegrees/1000m};decimal[] maxima={200,200,100,10,10,10,600,15};
 for(int j=0;j<boxes.Length;j++){int row=j<4?j:j==6?8:j==7?7:j+1;panel.Controls.Add(new Label{Text=labels[j],AutoSize=true,Anchor=AnchorStyles.Left},0,row);boxes[j]=new ClickToEditNumericUpDown{Minimum=j==6?50:0,Maximum=maxima[j],DecimalPlaces=j>=3&&j!=6?1:0,Increment=j==6?10:j>=3?.1m:1,Value=values[j],Width=115};panel.Controls.Add(boxes[j],1,row);}
 antiClipEnabled.Checked=value.AdsReloadAntiClipEnabled;panel.Controls.Add(antiClipEnabled,0,4);panel.SetColumnSpan(antiClipEnabled,2);antiClipEnabled.CheckedChanged+=(s,e)=>UpdateAntiClipControls();UpdateAntiClipControls();
 panel.RowStyles.Add(new RowStyle(SizeType.Percent,100));panel.RowStyles.Add(new RowStyle(SizeType.Absolute,40));
 var help=new Label{Text="100%为已测动作幅度；默认平面20%、前后50%。\r\n防穿模补偿默认开启。取消勾选会关闭整项额外补偿，仍保留ADS换弹本体。\r\n三个上限只限制相对本体增加的补偿：平面约束上下和左右，前后单独约束，补偿额外角度默认2.0度；补偿额外平面默认2.0厘米、前后默认0.5厘米。设为0表示该方向不允许额外偏移或旋转；完全关闭补偿请取消勾选。关闭后保留参数值。",Dock=DockStyle.Fill,AutoSize=false};panel.Controls.Add(help,0,9);panel.SetColumnSpan(help,2);
 var buttons=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft};var ok=new Button{Text="确定",DialogResult=DialogResult.OK,Width=85,Height=30};var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel,Width=85,Height=30};buttons.Controls.AddRange(new Control[]{ok,cancel});panel.Controls.Add(buttons,0,10);panel.SetColumnSpan(buttons,2);AcceptButton=ok;CancelButton=cancel;
 }
 void UpdateAntiClipControls(){boxes[4].Enabled=boxes[5].Enabled=boxes[7].Enabled=antiClipEnabled.Checked;}
 public void CopyTo(Settings v){v.AdsReloadPlanePercent=(int)boxes[0].Value;v.AdsReloadDepthPercent=(int)boxes[1].Value;v.AdsReloadRollPercent=(int)boxes[2].Value;v.AdsReloadRollCapMilliDegrees=(int)(boxes[3].Value*1000);v.AdsReloadAntiClipPlaneMm=(int)(boxes[4].Value*10);v.AdsReloadAntiClipDepthMm=(int)(boxes[5].Value*10);v.AdsReloadBlendMs=(int)boxes[6].Value;v.AdsReloadAntiClipEnabled=antiClipEnabled.Checked;v.AdsReloadAntiClipAngleCapMilliDegrees=(int)(boxes[7].Value*1000);v.Validate();}
}}
