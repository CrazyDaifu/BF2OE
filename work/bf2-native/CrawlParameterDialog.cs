using System;using System.Drawing;using System.Windows.Forms;
namespace BF2Patcher {internal sealed class CrawlParameterDialog:Form {
 readonly ComboBox mode=new ClickToEditComboBox{DropDownStyle=ComboBoxStyle.DropDownList};readonly ComboBox[] slots=new ComboBox[8];
 public CrawlParameterDialog(Settings s){Text="匍匐动作改善设置";ClientSize=new Size(520,470);Font=new Font("Microsoft YaHei UI",10);StartPosition=FormStartPosition.CenterParent;FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=MinimizeBox=false;
 var panel=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(12),ColumnCount=2,RowCount=11};panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,44));panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,56));Controls.Add(panel);
 mode.Items.AddRange(new object[]{"替换匍匐动作","普通匍匐贴地修复"});mode.SelectedIndex=s.CrawlMode-1;panel.Controls.Add(new Label{Text="整体方案",AutoSize=true},0,0);panel.Controls.Add(mode,1,0);
 for(int i=0;i<8;i++){slots[i]=new ClickToEditComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Dock=DockStyle.Fill};slots[i].Items.AddRange(new object[]{"原版","替换匍匐并贴地","原动作贴地修复"});slots[i].SelectedIndex=s.CrawlSlot(i+1);panel.Controls.Add(new Label{Text="装备栏 "+(i+1)+(i==0?"（近战武器）":""),AutoSize=true},0,i+1);panel.Controls.Add(slots[i],1,i+1);}
 for(int i=0;i<9;i++)panel.RowStyles.Add(new RowStyle(SizeType.Absolute,32));panel.RowStyles.Add(new RowStyle(SizeType.Absolute,95));panel.RowStyles.Add(new RowStyle(SizeType.Absolute,38));
 var help=new Label{Dock=DockStyle.Fill,Text="装备栏编号按武器配置，1 栏为近战武器。\r\n默认为「替换匍匐动作」，1–3 栏替换并贴地，4–8 栏沿用原版。\r\n选择「普通匍匐贴地修复」时，替换栏沿用原动作并贴地。无法替换时也沿用原动作贴地。抓钩和不支持的骨架沿用原版。"};panel.Controls.Add(help,0,9);panel.SetColumnSpan(help,2);
 var flow=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft};var ok=new Button{Text="确定",DialogResult=DialogResult.OK};var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel};flow.Controls.AddRange(new Control[]{ok,cancel});panel.Controls.Add(flow,0,10);panel.SetColumnSpan(flow,2);AcceptButton=ok;CancelButton=cancel;
 }
 public void CopyTo(Settings s){s.CrawlMode=mode.SelectedIndex+1;for(int i=0;i<8;i++)s.SetCrawlSlot(i+1,slots[i].SelectedIndex);}
}}
