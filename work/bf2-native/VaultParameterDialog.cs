using System;
using System.Collections.Generic;
using System.Drawing;
using System.Windows.Forms;

namespace BF2Patcher {
    internal sealed class VaultParameterDialog : Form {
        sealed class Parameter {
            internal readonly NumericUpDown Control;
            internal readonly Func<Settings,int> Read;
            internal readonly Action<Settings,int> Write;
            internal readonly int Scale;

            internal Parameter(string name,int minimum,int maximum,int step,int scale,
                Func<Settings,int> read,Action<Settings,int> write) {
                Read=read;Write=write;Scale=scale;
                Control=new ClickToEditNumericUpDown {
                    Name=name,Minimum=(decimal)minimum/scale,Maximum=(decimal)maximum/scale,
                    Increment=(decimal)step/scale,DecimalPlaces=scale==1?0:3,
                    Width=87,Anchor=AnchorStyles.Right
                };
            }
        }

        readonly List<Parameter> parameters=new List<Parameter>();
        readonly Label error=new Label {Name="vaultHeightError",AutoSize=true,ForeColor=Color.Firebrick};
        readonly NumericUpDown minimumHeight;
        internal Settings Result {get;private set;}

        internal VaultParameterDialog(Settings current) {
            Text="步兵翻越设置";
            Font=new Font("Microsoft YaHei UI",10);
            AutoScaleMode=AutoScaleMode.Font;
            ClientSize=new Size(620,340);
            FormBorderStyle=FormBorderStyle.FixedDialog;
            StartPosition=FormStartPosition.CenterParent;
            MaximizeBox=MinimizeBox=false;

            var layout=new TableLayoutPanel {Dock=DockStyle.Fill,Padding=new Padding(12),ColumnCount=2,RowCount=3};
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,50));
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,50));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute,26));
            layout.RowStyles.Add(new RowStyle(SizeType.Absolute,38));
            var trigger=AddGroup(layout,"翻越判定",0);
            minimumHeight=Add(trigger,"vaultMinHeight","最低障碍高度（毫米）",200,700,10,1,s=>s.VaultMinHeightMm,(s,v)=>s.VaultMinHeightMm=v);
            Add(trigger,"vaultMaxHeight","最高障碍高度（毫米）",600,1850,10,1,s=>s.VaultMaxHeightMm,(s,v)=>s.VaultMaxHeightMm=v);
            Add(trigger,"vaultReach","向前探测距离（毫米）",500,1500,10,1,s=>s.VaultReachMm,(s,v)=>s.VaultReachMm=v);
            Add(trigger,"vaultLandingRise","越墙后最大升高（毫米）",0,500,10,1,s=>s.VaultLandingRiseMm,(s,v)=>s.VaultLandingRiseMm=v);
            Add(trigger,"vaultLandingDrop","越墙后最大下降（毫米）",0,800,10,1,s=>s.VaultLandingDropMm,(s,v)=>s.VaultLandingDropMm=v);

            var hand=AddGroup(layout,"右手装备动作",1);
            Add(hand,"vaultHandShift","侧移距离（毫米）",0,120,5,1,s=>s.VaultHandShiftMm,(s,v)=>s.VaultHandShiftMm=v);
            Add(hand,"vaultHandLower","下移距离（毫米）",0,180,5,1,s=>s.VaultHandLowerMm,(s,v)=>s.VaultHandLowerMm=v);
            Add(hand,"vaultHandRetreat","后移距离（毫米）",0,150,5,1,s=>s.VaultHandRetreatMm,(s,v)=>s.VaultHandRetreatMm=v);
            Add(hand,"vaultHandDip","下压角度（°）",0,30000,1000,1000,s=>s.VaultHandDipMilliDegrees,(s,v)=>s.VaultHandDipMilliDegrees=v);
            Add(hand,"vaultHandRaise","上抬角度（°）",0,45000,1000,1000,s=>s.VaultHandRaiseMilliDegrees,(s,v)=>s.VaultHandRaiseMilliDegrees=v);
            Add(hand,"vaultHandRoll","滚转角度（°）",0,20000,1000,1000,s=>s.VaultHandRollMilliDegrees,(s,v)=>s.VaultHandRollMilliDegrees=v);

            layout.Controls.Add(error,0,1);
            layout.SetColumnSpan(error,2);
            var buttons=new FlowLayoutPanel {Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft,WrapContents=false};
            var ok=new Button {Name="vaultAccept",Text="确定",Width=82,Height=29};
            var cancel=new Button {Text="取消",DialogResult=DialogResult.Cancel,Width=82,Height=29};
            var defaults=new Button {Name="vaultDefaults",Text="恢复默认值",Width=110,Height=29};
            ok.Click+=(s,e)=>Save(current);
            defaults.Click+=(s,e)=>LoadValues(new Settings());
            buttons.Controls.Add(ok);buttons.Controls.Add(cancel);buttons.Controls.Add(defaults);
            layout.Controls.Add(buttons,0,2);
            layout.SetColumnSpan(buttons,2);
            Controls.Add(layout);
            AcceptButton=ok;CancelButton=cancel;
            LoadValues(current);
        }

        static TableLayoutPanel AddGroup(TableLayoutPanel layout,string text,int column) {
            var group=new GroupBox {Text=text,Dock=DockStyle.Fill,Padding=new Padding(8)};
            var rows=new TableLayoutPanel {Dock=DockStyle.Fill,ColumnCount=2,RowCount=0};
            rows.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            rows.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            group.Controls.Add(rows);
            layout.Controls.Add(group,column,0);
            return rows;
        }

        NumericUpDown Add(TableLayoutPanel rows,string name,string label,int minimum,int maximum,int step,int scale,
            Func<Settings,int> read,Action<Settings,int> write) {
            var item=new Parameter(name,minimum,maximum,step,scale,read,write);
            item.Control.AccessibleName=label;
            parameters.Add(item);
            var row=rows.RowCount++;
            rows.RowStyles.Add(new RowStyle(SizeType.Absolute,34));
            rows.Controls.Add(new Label {Text=label,AutoSize=true,Anchor=AnchorStyles.Left},0,row);
            rows.Controls.Add(item.Control,1,row);
            return item.Control;
        }

        void LoadValues(Settings value) {
            foreach(var item in parameters)item.Control.Value=(decimal)item.Read(value)/item.Scale;
            error.Text=String.Empty;
        }

        void Save(Settings current) {
            var value=current.Clone();
            foreach(var item in parameters)item.Write(value,(int)(item.Control.Value*item.Scale));
            if(!value.HasValidVaultHeightRange){
                error.Text=Settings.InvalidVaultHeightMessage;
                minimumHeight.Focus();
                return;
            }
            Result=value;
            DialogResult=DialogResult.OK;
        }
    }
}
