using System;using System.Linq;using System.Collections.Generic;using System.Drawing;using System.Globalization;using System.Windows.Forms;
namespace BF2Patcher {
internal sealed class WeaponActionsDialog:Form {
 readonly Settings draft;readonly Dictionary<string,CheckBox> checks=new Dictionary<string,CheckBox>();
 readonly Panel body=new Panel{Dock=DockStyle.Fill,AutoScroll=true};
 sealed class GenericHolsterBinding {
  internal readonly NumericUpDown Input;
  internal readonly Func<Settings,int> Read;
  internal readonly Action<Settings,int> Write;
  internal readonly int Units;
  internal GenericHolsterBinding(NumericUpDown input,Func<Settings,int> read,Action<Settings,int> write,int units){
   Input=input;Read=read;Write=write;Units=units;
  }
 }
 readonly List<GenericHolsterBinding> genericHolsterParameters=new List<GenericHolsterBinding>();
 FlowLayoutPanel GenericHolsterRow(string name,string label,int minimum,int maximum,int step,
                                  Func<Settings,int> read,Action<Settings,int> write,int units=1){
  var row=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(44,0,0,4)};
  row.Controls.Add(new Label{Text=label,AutoSize=true,Padding=new Padding(0,5,0,0)});
  var input=new ClickToEditNumericUpDown{Name=name,Minimum=(decimal)minimum/units,Maximum=(decimal)maximum/units,
    Increment=(decimal)step/units,DecimalPlaces=step<units?1:0,Width=100};
  genericHolsterParameters.Add(new GenericHolsterBinding(input,read,write,units));
  row.Controls.Add(input);
  return row;
 }
 void FillGenericHolsterParameters(){
  foreach(var binding in genericHolsterParameters)
   binding.Input.Value=(decimal)binding.Read(draft)/binding.Units;
 }
 readonly ComboBox firstDeployTriggerMode=new ClickToEditComboBox{Name="firstDeployTriggerMode",DropDownStyle=ComboBoxStyle.DropDownList,Width=390};
 readonly NumericUpDown chamberCapacityThreshold=new ClickToEditNumericUpDown{Name="chamberCapacityThreshold",Minimum=0,Maximum=1000,Increment=1,Width=100};
 readonly NumericUpDown chamberCapacityMaximum=new ClickToEditNumericUpDown{Name="chamberCapacityMaximum",Minimum=1,Maximum=10000,Increment=1,Width=100};
 void FillChamberCapacityParameters(){
  chamberCapacityThreshold.Value=draft.ChamberCapacityThreshold;
  chamberCapacityMaximum.Value=draft.ChamberCapacityMaximum;
 }
 readonly NumericUpDown fastReloadReuse=new ClickToEditNumericUpDown{Name="fastReloadReuse",Minimum=1,Maximum=3,Increment=.01M,DecimalPlaces=2,Width=100};
 readonly CheckBox defaultSideCrosshairEnabled=new CheckBox{Name="defaultSideCrosshairEnabled",Text="通用侧瞄补充十字准星（默认开启）",AutoSize=true,Margin=new Padding(22,0,0,8)};
 readonly CheckBox defaultSideDirectionLimitEnabled=new CheckBox{Name="defaultSideDirectionLimitEnabled",Text="指向限制（默认开启）",AutoSize=true,Margin=new Padding(22,0,0,8)};
 readonly NumericUpDown defaultSideDirectionLimit=new ClickToEditNumericUpDown{Name="defaultSideDirectionLimit",Minimum=.5M,Maximum=15,Increment=.1M,DecimalPlaces=1,Width=100};
 readonly NumericUpDown defaultSideRoll=new ClickToEditNumericUpDown{Name="defaultSideRoll",Minimum=-30,Maximum=30,Increment=.5M,DecimalPlaces=1,Width=100};
 readonly NumericUpDown defaultSideCap=new ClickToEditNumericUpDown{Name="defaultSideCap",Minimum=1,Maximum=10,Increment=.01M,DecimalPlaces=2,Width=100};
 readonly NumericUpDown defaultSideHorizontal=new ClickToEditNumericUpDown{Name="defaultSideHorizontal",Minimum=-500,Maximum=500,Increment=1,Width=100};
 readonly NumericUpDown defaultSideLowering=new ClickToEditNumericUpDown{Name="defaultSideLowering",Minimum=0,Maximum=200,Increment=1,Width=100};
 readonly NumericUpDown inspect=new ClickToEditNumericUpDown{Minimum=200,Maximum=1000,Increment=10,Width=100};
 static readonly int[] ZoomKeyCodes=CreateZoomKeyCodes();
 static readonly string[] ZoomKeyNames=CreateZoomKeyNames();
 readonly ComboBox zoomKey=new ComboBox{Name="weaponMultiZoomKey",DropDownStyle=ComboBoxStyle.DropDownList,Width=100};
 readonly Label zoomKeyWarning=new Label{Name="weaponMultiZoomKeyWarning",AutoSize=true,MaximumSize=new Size(630,0),Margin=new Padding(22,0,0,8),ForeColor=Color.DarkRed,Visible=false};
 readonly NumericUpDown wheelThreshold=new ClickToEditNumericUpDown{Name="weaponMultiZoomWheelThreshold",Minimum=1,Maximum=5,Increment=1,DecimalPlaces=0,Width=100};
 readonly CheckBox wheelDiscardExcess=new CheckBox{Name="weaponMultiZoomWheelDiscardExcess",Text=WeaponActionModule.MultiZoomWheelDiscardLabel,AutoSize=true,Margin=new Padding(22,0,0,8)};
 readonly NumericUpDown wheelStepWait=new ClickToEditNumericUpDown{Name="weaponMultiZoomWheelStepWaitMs",Minimum=0,Maximum=5,Increment=.05M,DecimalPlaces=2,Width=100};
 static int[] CreateZoomKeyCodes(){
  var codes=new List<int>();
  for(int code=(int)Keys.A;code<=(int)Keys.Z;code++)codes.Add(code);
  for(int code=(int)Keys.D0;code<=(int)Keys.D9;code++)codes.Add(code);
  for(int code=(int)Keys.F1;code<=(int)Keys.F12;code++)codes.Add(code);
  return codes.ToArray();
 }
 static string[] CreateZoomKeyNames(){
  var names=new List<string>();
  for(char name='A';name<='Z';name++)names.Add(name.ToString());
  for(char name='0';name<='9';name++)names.Add(name.ToString());
  for(int number=1;number<=12;number++)names.Add("F"+number.ToString(CultureInfo.InvariantCulture));
  return names.ToArray();
 }
 static int ZoomKeyIndex(int virtualKey){
  int index=Array.IndexOf(ZoomKeyCodes,virtualKey);
  return index>=0?index:Array.IndexOf(ZoomKeyCodes,(int)Keys.V);
 }
 internal static string ZoomKeyLabel(int virtualKey){
  int index=Array.IndexOf(ZoomKeyCodes,virtualKey);
  return index>=0?ZoomKeyNames[index]:"VK "+virtualKey.ToString(CultureInfo.InvariantCulture);
 }
 public WeaponActionsDialog(Settings value){
  draft=value.Clone();Text="武器动作系统";Font=new Font("Microsoft YaHei UI",10);AutoScaleMode=AutoScaleMode.Dpi;
  ClientSize=new Size(720,760);MinimumSize=new Size(640,590);StartPosition=FormStartPosition.CenterParent;MinimizeBox=MaximizeBox=false;
  var layout=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=3,Padding=new Padding(14)};
  layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));Controls.Add(layout);
  layout.Controls.Add(new Label{Text="部署 → 持枪 ⇄ 瞄准／开火／换弹 → 收枪\r\n基础功能固定开启，其余动作可独立选择；确认后还需在主窗口应用保存。",AutoSize=true,Margin=new Padding(0,0,0,12)},0,0);
  layout.Controls.Add(body,0,1);
  var items=new TableLayoutPanel{Dock=DockStyle.Top,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,ColumnCount=1,RowCount=0};
  items.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));body.Controls.Add(items);
  firstDeployTriggerMode.Items.AddRange(new object[]{"0 · 仅出生部署","1 · 出生部署及捡起兵种装备（默认）"});
  firstDeployTriggerMode.SelectedIndex=draft.FirstDeployTriggerMode;
  var firstDeployRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(22,0,0,8)};
  firstDeployRow.Controls.Add(new Label{Text="首次部署动作触发范围",AutoSize=true,Padding=new Padding(0,5,0,0)});firstDeployRow.Controls.Add(firstDeployTriggerMode);
  FillChamberCapacityParameters();
  var chamberRows=new TableLayoutPanel{AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,ColumnCount=2,RowCount=2,Margin=new Padding(22,0,0,8)};
  chamberRows.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
  chamberRows.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
  chamberRows.Controls.Add(new Label{Text="排除的低弹匣容量（≤ 此值，默认 6 发）",AutoSize=true,Padding=new Padding(0,5,0,0)},0,0);
  chamberRows.Controls.Add(chamberCapacityThreshold,1,0);
  chamberRows.Controls.Add(new Label{Text="弹匣容量上限（含此值，默认 75 发）",AutoSize=true,Padding=new Padding(0,5,0,0)},0,1);
  chamberRows.Controls.Add(chamberCapacityMaximum,1,1);
  inspect.Value=draft.InspectMs;var inspectRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(22,0,0,8)};
  inspectRow.Controls.Add(new Label{Text="检视长按时间（ms，默认 350）",AutoSize=true,Padding=new Padding(0,5,0,0)});inspectRow.Controls.Add(inspect);
  fastReloadReuse.Value=draft.FastReloadReusePercent/100m;
  var fastReloadReuseRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(22,0,0,8)};
  fastReloadReuseRow.Controls.Add(new Label{Text=WeaponActionModule.FastReloadReuseLabel,AutoSize=true,Padding=new Padding(0,5,0,0)});
  fastReloadReuseRow.Controls.Add(fastReloadReuse);
  zoomKey.Items.AddRange(ZoomKeyNames);
  zoomKey.SelectedIndex=ZoomKeyIndex(draft.WeaponMultiZoomKey);
  wheelThreshold.Value=WheelThresholdValue(draft.WeaponMultiZoomWheelThreshold);
  wheelDiscardExcess.Checked=draft.WeaponMultiZoomWheelDiscardExcess;
  wheelStepWait.Value=WheelStepWaitSeconds(draft.WeaponMultiZoomWheelStepWaitMs);
  var zoomKeyRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(22,0,0,8)};
  zoomKeyRow.Controls.Add(new Label{Text="变焦按键",AutoSize=true,Padding=new Padding(0,5,0,0)});zoomKeyRow.Controls.Add(zoomKey);
  var zoomKeyNote=new Label{Text="可选按键：A–Z、0–9、F1–F12；默认 V。修改在应用并重新启动游戏后生效。避免选择移动、开火、瞄准等常用键。",AutoSize=true,MaximumSize=new Size(630,0),Margin=new Padding(22,0,0,8),ForeColor=Color.DimGray};
  var wheelThresholdRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(22,0,0,8)};
  wheelThresholdRow.Controls.Add(new Label{Text=WeaponActionModule.MultiZoomWheelThresholdLabel,AutoSize=true,Padding=new Padding(0,5,0,0)});wheelThresholdRow.Controls.Add(wheelThreshold);
  var wheelThresholdNote=new Label{Text=WeaponActionModule.MultiZoomWheelThresholdNote,AutoSize=true,MaximumSize=new Size(630,0),Margin=new Padding(22,0,0,8),ForeColor=Color.DimGray};
  var wheelDiscardNote=new Label{Text=WeaponActionModule.MultiZoomWheelDiscardNote,AutoSize=true,MaximumSize=new Size(630,0),Margin=new Padding(44,0,0,8),ForeColor=Color.DimGray};
  var wheelWaitRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(44,0,0,8)};
  wheelWaitRow.Controls.Add(new Label{Text=WeaponActionModule.MultiZoomWheelWaitLabel,AutoSize=true,Padding=new Padding(0,5,0,0)});wheelWaitRow.Controls.Add(wheelStepWait);
  var wheelWaitNote=new Label{Text=WeaponActionModule.MultiZoomWheelWaitNote,AutoSize=true,MaximumSize=new Size(630,0),Margin=new Padding(44,0,0,8),ForeColor=Color.DimGray};
  var ads=new Button{Text="ADS 换弹参数…",AutoSize=true,Height=32,Margin=new Padding(22,0,0,8)};
  ads.Click+=(s,e)=>{using(var dialog=new AdsReloadParameterDialog(draft)){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK)dialog.CopyTo(draft);}};
  var sideDefaults=new Settings();
  defaultSideHorizontal.Value=draft.DefaultSideHorizontalMm;var horizontalRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(22,0,0,8)};
  horizontalRow.Controls.Add(new Label{Text="默认侧瞄水平移动（mm，右正左负；默认"+sideDefaults.DefaultSideHorizontalMm+"）",AutoSize=true,Padding=new Padding(0,5,0,0)});horizontalRow.Controls.Add(defaultSideHorizontal);
  defaultSideLowering.Value=draft.DefaultSideLoweringMm;var sideRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(22,0,0,8)};
  sideRow.Controls.Add(new Label{Text="默认侧瞄整体下移（mm，默认"+sideDefaults.DefaultSideLoweringMm+"；仅无专用动作时）",AutoSize=true,Padding=new Padding(0,5,0,0)});sideRow.Controls.Add(defaultSideLowering);
  defaultSideCap.Value=(decimal)draft.DefaultSideMaxMagnificationPermille/1000;var capRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(22,0,0,8)};
  capRow.Controls.Add(new Label{Text="通用侧瞄倍率上限（倍，默认 1.50）",AutoSize=true,Padding=new Padding(0,5,0,0)});capRow.Controls.Add(defaultSideCap);
  defaultSideRoll.Value=(decimal)draft.DefaultSideRollMilliDegrees/1000;var rollRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(22,0,0,8)};
  rollRow.Controls.Add(new Label{Text="通用侧瞄左倾（度，默认 30；负数向右）",AutoSize=true,Padding=new Padding(0,5,0,0)});rollRow.Controls.Add(defaultSideRoll);
  defaultSideCrosshairEnabled.Checked=draft.DefaultSideCrosshairEnabled;
  defaultSideDirectionLimitEnabled.Checked=draft.DefaultSideDirectionLimitEnabled;
  defaultSideDirectionLimit.Value=(decimal)draft.DefaultSideDirectionLimitMilliDegrees/1000;
  defaultSideDirectionLimit.Enabled=defaultSideDirectionLimitEnabled.Checked;
  defaultSideDirectionLimitEnabled.CheckedChanged+=(s,e)=>{defaultSideDirectionLimit.Enabled=defaultSideDirectionLimitEnabled.Checked;};
  var directionLimitRow=new FlowLayoutPanel{AutoSize=true,Margin=new Padding(44,0,0,8)};
  directionLimitRow.Controls.Add(new Label{Text="允许偏角（度，默认4.0）",AutoSize=true,Padding=new Padding(0,5,0,0)});directionLimitRow.Controls.Add(defaultSideDirectionLimit);
  int section=-1;
  foreach(var capability in WeaponActionModule.Capabilities
           .OrderBy(x=>WeaponActionModule.SectionIndex(x.Key)).ThenByDescending(x=>SettingsRegistry.IsFixedFeature(x.Key))){
   int nextSection=WeaponActionModule.SectionIndex(capability.Key);
   if(section!=nextSection){
    section=nextSection;
    var heading=new Label{Name="weaponActionSection"+section,Text=WeaponActionModule.SectionTitles[section],
        AutoSize=true,Font=new Font(Font,FontStyle.Bold),Margin=new Padding(0,8,0,8)};
    items.RowStyles.Add(new RowStyle(SizeType.AutoSize));items.Controls.Add(heading,0,items.RowCount++);
   }
   var block=new TableLayoutPanel{Dock=DockStyle.Top,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,ColumnCount=1,RowCount=2,Margin=new Padding(0,0,0,8)};
   if(SettingsRegistry.IsFixedFeature(capability.Key))block.Controls.Add(new Label{Text=capability.Name+" · 内置",Name=capability.Key,AutoSize=true,MaximumSize=new Size(630,0)},0,0);
   else {var check=new CheckBox{Text=capability.Name,Name=capability.Key,Checked=WeaponActionModule.Enabled(draft,capability.Key),AutoSize=true};if(capability.Key=="weapon-multi-zoom")check.Enabled=WeaponActionModule.Available(draft,capability.Key);checks.Add(capability.Key,check);block.Controls.Add(check,0,0);}
   block.Controls.Add(new Label{Text=capability.Hint,AutoSize=true,MaximumSize=new Size(630,0),Margin=new Padding(22,0,0,0),ForeColor=Color.DimGray},0,1);
   if(capability.Key=="equipment-lifecycle")block.Controls.Add(firstDeployRow,0,2);
   if(capability.Key=="generic-holster"){
    block.Controls.Add(GenericHolsterRow("genericHolsterDurationMs","时长（ms）",100,2000,1,
      s=>s.GenericHolsterDurationMs,(s,v)=>s.GenericHolsterDurationMs=v),0,2);
    block.Controls.Add(GenericHolsterRow("genericHolsterPitchMilliDegrees","上仰角（度，正值上仰）",-60000,60000,100,
      s=>s.GenericHolsterPitchMilliDegrees,(s,v)=>s.GenericHolsterPitchMilliDegrees=v,1000),0,3);
    block.Controls.Add(GenericHolsterRow("genericHolsterAdsRollMilliDegrees","ADS轴滚转（度，正值左滚）",-90000,90000,100,
      s=>s.GenericHolsterAdsRollMilliDegrees,(s,v)=>s.GenericHolsterAdsRollMilliDegrees=v,1000),0,4);
    block.Controls.Add(GenericHolsterRow("genericHolsterScreenRollMilliDegrees","屏幕滚转（度，正值逆时针）",-90000,90000,100,
      s=>s.GenericHolsterScreenRollMilliDegrees,(s,v)=>s.GenericHolsterScreenRollMilliDegrees=v,1000),0,5);
    block.Controls.Add(GenericHolsterRow("genericHolsterLoweringMm","下移（mm）",0,1500,1,
      s=>s.GenericHolsterLoweringMm,(s,v)=>s.GenericHolsterLoweringMm=v),0,6);
    block.Controls.Add(GenericHolsterRow("genericHolsterRetreatMm","后收（mm）",0,750,1,
      s=>s.GenericHolsterRetreatMm,(s,v)=>s.GenericHolsterRetreatMm=v),0,7);
    block.Controls.Add(GenericHolsterRow("genericHolsterRotationLeadPercent","旋转领先（%）",0,100,1,
      s=>s.GenericHolsterRotationLeadPercent,(s,v)=>s.GenericHolsterRotationLeadPercent=v),0,8);
    block.Controls.Add(GenericHolsterRow("genericHolsterLoweringExponent","下移曲线指数",1,5,1,
      s=>s.GenericHolsterLoweringExponent,(s,v)=>s.GenericHolsterLoweringExponent=v),0,9);
    block.Controls.Add(GenericHolsterRow("genericHolsterRetreatExponent","后收曲线指数",1,5,1,
      s=>s.GenericHolsterRetreatExponent,(s,v)=>s.GenericHolsterRetreatExponent=v),0,10);
    block.Controls.Add(new Label{Text="受支持的手持装备共用这些参数。默认：时长 600 ms，上仰 20°，ADS 轴滚转 20°，屏幕滚转 13°，下移 650 mm，后收 280 mm，旋转领先 22%，下移和后收曲线指数分别为 3 和 2。旋转领先越大，旋转越早；曲线指数越大，位移越集中在后段，均不增加总时长。新参数从下次收枪开始生效。",AutoSize=true,MaximumSize=new Size(600,0),Margin=new Padding(44,0,0,8),ForeColor=Color.DimGray},0,11);
   }
   if(capability.Key=="mcx-chamber")block.Controls.Add(chamberRows,0,2);
   if(capability.Key=="weapon-multi-zoom"){zoomKey.Enabled=WeaponActionModule.Available(draft,capability.Key);UpdateWheelOptionsEnabled(WeaponActionModule.Available(draft,capability.Key));wheelDiscardExcess.CheckedChanged+=(s,e)=>{wheelStepWait.Enabled=WeaponActionModule.Available(draft,"weapon-multi-zoom")&&wheelDiscardExcess.Checked;};block.Controls.Add(zoomKeyRow,0,2);block.Controls.Add(zoomKeyNote,0,3);block.Controls.Add(zoomKeyWarning,0,4);block.Controls.Add(wheelThresholdRow,0,5);block.Controls.Add(wheelThresholdNote,0,6);block.Controls.Add(wheelDiscardExcess,0,7);block.Controls.Add(wheelDiscardNote,0,8);block.Controls.Add(wheelWaitRow,0,9);block.Controls.Add(wheelWaitNote,0,10);}
   if(capability.Key=="hold-reload-idle")block.Controls.Add(inspectRow,0,2);
   if(capability.Key=="modern-reload")block.Controls.Add(fastReloadReuseRow,0,2);
   if(capability.Key=="ads-reload")block.Controls.Add(ads,0,2);
   if(capability.Key=="aim-mode-switch"){block.Controls.Add(sideRow,0,2);block.Controls.Add(capRow,0,3);block.Controls.Add(rollRow,0,4);block.Controls.Add(horizontalRow,0,5);block.Controls.Add(defaultSideDirectionLimitEnabled,0,6);block.Controls.Add(directionLimitRow,0,7);block.Controls.Add(new Label{Text="仅作用于通用 SIDE 姿态。允许偏角越小，枪口指向约束越强；超过半阈值后平滑限制偏转。关闭后恢复原姿态计算并保留偏角；不影响专用侧瞄动作或实际弹道。",AutoSize=true,MaximumSize=new Size(630,0),Margin=new Padding(22,0,0,8),ForeColor=Color.DimGray},0,8);block.Controls.Add(defaultSideCrosshairEnabled,0,9);block.Controls.Add(new Label{Text="武器原本没有腰射准星时，进入通用侧瞄显示默认十字准星；退出后恢复原显示。已有准星和专用侧瞄保持原设置。",AutoSize=true,MaximumSize=new Size(630,0),Margin=new Padding(22,0,0,8),ForeColor=Color.DimGray},0,10);}
   items.RowStyles.Add(new RowStyle(SizeType.AutoSize));items.Controls.Add(block,0,items.RowCount++);
   }
  zoomKey.SelectedIndexChanged+=(s,e)=>UpdateWeaponMultiZoomWarning();
  UpdateWeaponMultiZoomWarning();
  FillGenericHolsterParameters();
  body.SizeChanged+=(s,e)=>{
   body.SuspendLayout();
   foreach(var block in items.Controls.OfType<TableLayoutPanel>())
    foreach(var hint in block.Controls.OfType<Label>())
     hint.MaximumSize=new Size(Math.Max(100,body.ClientSize.Width-SystemInformation.VerticalScrollBarWidth-block.Margin.Horizontal-hint.Margin.Horizontal),0);
   body.ResumeLayout(true);
  };
  var footer=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true,FlowDirection=FlowDirection.RightToLeft,WrapContents=true};layout.Controls.Add(footer,0,2);
  var ok=new Button{Text="确定",DialogResult=DialogResult.OK,Width=90,Height=32};var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel,Width=90,Height=32};
   var defaults=new Button{Text="恢复默认",Name="weaponActionDefaults",Width=130,Height=32};defaults.Click+=(s,e)=>{WeaponActionModule.ResetDefaults(draft);firstDeployTriggerMode.SelectedIndex=draft.FirstDeployTriggerMode;FillGenericHolsterParameters();FillChamberCapacityParameters();foreach(string key in checks.Keys)checks[key].Checked=WeaponActionModule.Enabled(draft,key);defaultSideRoll.Value=(decimal)new Settings().DefaultSideRollMilliDegrees/1000;defaultSideHorizontal.Value=draft.DefaultSideHorizontalMm;defaultSideLowering.Value=new Settings().DefaultSideLoweringMm;defaultSideCap.Value=(decimal)new Settings().DefaultSideMaxMagnificationPermille/1000;defaultSideDirectionLimitEnabled.Checked=draft.DefaultSideDirectionLimitEnabled;defaultSideDirectionLimit.Value=(decimal)draft.DefaultSideDirectionLimitMilliDegrees/1000;defaultSideCrosshairEnabled.Checked=draft.DefaultSideCrosshairEnabled;inspect.Value=Settings.DefaultInspectMs;fastReloadReuse.Value=draft.FastReloadReusePercent/100m;zoomKey.SelectedIndex=ZoomKeyIndex(draft.WeaponMultiZoomKey);wheelThreshold.Value=WheelThresholdValue(draft.WeaponMultiZoomWheelThreshold);wheelDiscardExcess.Checked=draft.WeaponMultiZoomWheelDiscardExcess;wheelStepWait.Value=WheelStepWaitSeconds(draft.WeaponMultiZoomWheelStepWaitMs);UpdateWheelOptionsEnabled(WeaponActionModule.Available(draft,"weapon-multi-zoom"));UpdateWeaponMultiZoomWarning();};
  footer.Controls.Add(cancel);footer.Controls.Add(ok);footer.Controls.Add(defaults);AcceptButton=ok;CancelButton=cancel;
 }
 internal void LocateCapability(string key){
  var heading=Controls.Find(key,true).FirstOrDefault();
  if(heading!=null)Shown+=(s,e)=>body.ScrollControlIntoView(heading.Parent);
 }
 void UpdateWeaponMultiZoomWarning(){
  string warning=!WeaponActionModule.Available(draft,"weapon-multi-zoom")?WeaponActionModule.MultiZoomHybridWarning
   :SelectedZoomKey()==draft.LensThermalToggleKey?WeaponActionModule.MultiZoomKeyConflictWarning:"";
  zoomKeyWarning.Text=warning.Length>0?UiLanguage.Translate(warning):"";
  zoomKeyWarning.Visible=warning.Length>0;
 }
  void UpdateWheelOptionsEnabled(bool available){
   wheelThreshold.Enabled=available;
   wheelDiscardExcess.Enabled=available;
   wheelStepWait.Enabled=available&&wheelDiscardExcess.Checked;
  }
  int SelectedZoomKey(){
   return zoomKey.SelectedIndex>=0&&zoomKey.SelectedIndex<ZoomKeyCodes.Length?ZoomKeyCodes[zoomKey.SelectedIndex]:(int)Keys.V;
  }
  static int WheelThresholdValue(int value){return value>=1&&value<=5?value:2;}
  static decimal WheelStepWaitSeconds(int value){return value>=0&&value<=5000?(decimal)value/1000m:0.30m;}
 public void CopyTo(Settings value){
  foreach(var binding in genericHolsterParameters)
   binding.Write(value,(int)(binding.Input.Value*binding.Units));
  value.FastReloadReusePercent=(int)(fastReloadReuse.Value*100);
  value.WeaponMultiZoomKey=SelectedZoomKey();
  value.WeaponMultiZoomWheelThreshold=(int)wheelThreshold.Value;
  value.WeaponMultiZoomWheelDiscardExcess=wheelDiscardExcess.Checked;
  value.WeaponMultiZoomWheelStepWaitMs=(int)Math.Round(wheelStepWait.Value*1000m);
  foreach(string key in WeaponActionModule.Keys){
   CheckBox check;
   value.Set(key,checks.TryGetValue(key,out check)?check.Checked:WeaponActionModule.Enabled(draft,key));
  }
  value.ChamberCapacityThreshold=(int)chamberCapacityThreshold.Value;
  value.ChamberCapacityMaximum=(int)chamberCapacityMaximum.Value;
  value.FirstDeployTriggerMode=firstDeployTriggerMode.SelectedIndex;value.DefaultSideRollMilliDegrees=(int)(defaultSideRoll.Value*1000);value.DefaultSideHorizontalMm=(int)defaultSideHorizontal.Value;value.DefaultSideLoweringMm=(int)defaultSideLowering.Value;value.DefaultSideMaxMagnificationPermille=(int)(defaultSideCap.Value*1000);value.DefaultSideDirectionLimitEnabled=defaultSideDirectionLimitEnabled.Checked;value.DefaultSideDirectionLimitMilliDegrees=(int)(defaultSideDirectionLimit.Value*1000);value.DefaultSideCrosshairEnabled=defaultSideCrosshairEnabled.Checked;value.InspectMs=(int)inspect.Value;value.CopyAdsReloadParameters(draft);}
}
}
