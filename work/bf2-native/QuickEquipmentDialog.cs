using System;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

namespace BF2Patcher {
    internal sealed class QuickEquipmentDialog:Form {
        readonly TabControl tabs=new TabControl{Name="quickEquipmentTabs",Dock=DockStyle.Fill};
        readonly ActionPage grenade,melee;
        readonly Label error=new Label{AutoSize=true,ForeColor=Color.Firebrick};

        internal const string Key="quick-equipment";
        internal static bool IsQuickAction(string key){
            return key=="quick-grenade"||key=="quick-fast"||key=="quick-melee"||key=="melee-fast";
        }
        internal static bool IsMelee(string key){return key=="quick-melee"||key=="melee-fast";}
        internal static string Summary(Settings value){
            if(UiLanguage.IsEnglish)return "Grenade "+(value.QuickGrenade?"on":"off")+" · Melee "+(value.QuickMelee?"on":"off");
            return "投雷 "+(value.QuickGrenade?"开启":"关闭")+" · 近战 "+(value.QuickMelee?"开启":"关闭");
        }
        internal static bool Pending(Settings before,Settings draft){
            return before.QuickGrenade!=draft.QuickGrenade||before.QuickMelee!=draft.QuickMelee||
                before.QuickFast!=draft.QuickFast||before.MeleeFast!=draft.MeleeFast||before.GrenadeMs!=draft.GrenadeMs||
                !draft.GrenadeFastParametersEqual(before)||!draft.MeleeFastParametersEqual(before);
        }

        internal QuickEquipmentDialog(Settings value,string feature=null){
            Text="快捷装备";Font=new Font("Microsoft YaHei UI",10);AutoScaleMode=AutoScaleMode.Dpi;
            ClientSize=new Size(540,390);MinimumSize=new Size(440,370);
            StartPosition=FormStartPosition.CenterParent;ShowInTaskbar=false;MinimizeBox=MaximizeBox=false;
            var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(12),ColumnCount=1,RowCount=3};
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            Controls.Add(layout);
            grenade=new ActionPage(true,value);
            melee=new ActionPage(false,value);
            tabs.TabPages.Add(grenade.Page);tabs.TabPages.Add(melee.Page);
            tabs.SelectedIndex=IsMelee(feature)?1:0;
            layout.Controls.Add(tabs,0,0);layout.Controls.Add(error,0,1);
            var footer=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true,FlowDirection=FlowDirection.RightToLeft};
            var ok=new Button{Name="quickEquipmentAccept",Text="确定",Width=90,Height=30};
            var cancel=new Button{Name="quickEquipmentCancel",Text="取消",DialogResult=DialogResult.Cancel,Width=90,Height=30};
            ok.Click+=(s,e)=>{
                var bad=grenade.InvalidRate??melee.InvalidRate;
                if(bad!=null){
                    tabs.SelectedTab=grenade.InvalidRate!=null?grenade.Page:melee.Page;
                    error.Text="阶段倍率应为 0 或 1–3 倍。";
                    bad.Focus();
                    return;
                }
                DialogResult=DialogResult.OK;
            };
            footer.Controls.Add(cancel);footer.Controls.Add(ok);layout.Controls.Add(footer,0,2);
            AcceptButton=ok;CancelButton=cancel;
        }

        internal void CopyTo(Settings value){
            value.QuickGrenade=value.GrenadeReturn=grenade.Active.Checked;
            value.QuickFast=grenade.Rhythm.SelectedIndex==1;
            value.GrenadeMs=(int)grenade.Threshold.Value;
            value.QuickDrawPercent=Percent(grenade.Draw);value.QuickRecoverPercent=Percent(grenade.Recover);
            value.QuickFastPercent=Percent(grenade.Return);
            value.QuickMelee=melee.Active.Checked;value.MeleeFast=melee.Rhythm.SelectedIndex==1;
            value.MeleeDrawPercent=Percent(melee.Draw);value.MeleeRecoverPercent=Percent(melee.Recover);
            value.MeleeFastPercent=Percent(melee.Return);
        }
        static int Percent(NumericUpDown input){return (int)(input.Value*100m);}

        sealed class ActionPage{
            internal readonly TabPage Page;
            internal readonly CheckBox Active;
            internal readonly ComboBox Rhythm;
            internal readonly NumericUpDown Threshold,Draw,Recover,Return;
            internal NumericUpDown InvalidRate {get{return new[]{Draw,Recover,Return}.FirstOrDefault(control=>control.Value>0&&control.Value<1);}}

            internal ActionPage(bool grenade,Settings value){
                string prefix=grenade?"quickGrenade":"quickMelee";
                string name=grenade?"快速投雷":"快速近战";
                Page=new TabPage(name){Name=prefix+"Page",AutoScroll=true};
                var layout=new TableLayoutPanel{Dock=DockStyle.Top,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,
                    ColumnCount=2,Padding=new Padding(12,10,12,4)};
                layout.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
                layout.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
                Page.Controls.Add(layout);
                Active=new CheckBox{Name=prefix+"Enabled",Text=UiLanguage.IsEnglish?(grenade?"Enable quick grenade":"Enable quick melee"):"启用"+name,AutoSize=true,Checked=grenade?value.QuickGrenade:value.QuickMelee};
                layout.Controls.Add(Active,0,0);layout.SetColumnSpan(Active,2);
                Rhythm=new ClickToEditComboBox{Name=prefix+"Rhythm",DropDownStyle=ComboBoxStyle.DropDownList,Width=140,Enabled=Active.Checked};
                Rhythm.Items.AddRange(new object[]{"原版节奏","利落节奏"});
                Rhythm.SelectedIndex=(grenade?value.QuickFast:value.MeleeFast)?1:0;
                Active.CheckedChanged+=(s,e)=>{
                    Rhythm.Enabled=Active.Checked;
                    Rhythm.SelectedIndex=Active.Checked?1:0;
                };
                Add(layout,"动作节奏",Rhythm,1);
                int row=2;
                if(grenade){
                    Threshold=new ClickToEditNumericUpDown{Name=prefix+"Threshold",Minimum=50,Maximum=1000,Increment=10,Value=value.GrenadeMs,Width=100};
                    Add(layout,"投雷判定时间（ms）",Threshold,row++);
                }
                Draw=Rate(prefix+"Draw",grenade?value.QuickDrawPercent:value.MeleeDrawPercent);
                Recover=Rate(prefix+"Recover",grenade?value.QuickRecoverPercent:value.MeleeRecoverPercent);
                Return=Rate(prefix+"Return",grenade?value.QuickFastPercent:value.MeleeFastPercent);
                Add(layout,"前摇 · 拿出到持握（倍）",Draw,row++);
                Add(layout,"后摇 · 动作后恢复（倍）",Recover,row++);
                Add(layout,"回切 · 原装备取出（倍）",Return,row++);
                var hint=new Label{Text=UiLanguage.IsEnglish?(grenade?"Tap and release to throw; hold to prepare, then release to throw.\r\n":"")+"For quick timing, 0 skips a phase and 1–3 scales its speed. Manual actions retain their original timing.":(grenade?"短按松开投掷；按住达到判定时间后进入准备，松开投掷。\r\n":"")+"利落节奏的阶段倍率：0 跳过，1–3 倍调整速度。普通手动操作沿用原节奏。",AutoSize=true,MaximumSize=new Size(375,0),Margin=new Padding(3,8,3,6)};
                layout.Controls.Add(hint,0,row++);layout.SetColumnSpan(hint,2);
                var restore=new Button{Name=prefix+"Defaults",Text="恢复本页参数默认",AutoSize=true};
                restore.Click+=(s,e)=>{
                    var defaults=new Settings();
                    if(grenade)Threshold.Value=defaults.GrenadeMs;
                    Draw.Value=(grenade?defaults.QuickDrawPercent:defaults.MeleeDrawPercent)/100m;
                    Recover.Value=(grenade?defaults.QuickRecoverPercent:defaults.MeleeRecoverPercent)/100m;
                    Return.Value=(grenade?defaults.QuickFastPercent:defaults.MeleeFastPercent)/100m;
                };
                layout.Controls.Add(restore,0,row);layout.SetColumnSpan(restore,2);
            }
            static NumericUpDown Rate(string name,int value){
                return new ClickToEditNumericUpDown{Name=name,Minimum=0,Maximum=3,DecimalPlaces=2,Increment=.05m,Value=value/100m,Width=100};
            }
            static void Add(TableLayoutPanel layout,string text,Control control,int row){
                layout.Controls.Add(new Label{Text=text,AutoSize=true,Anchor=AnchorStyles.Left,Margin=new Padding(3,5,12,5)},0,row);
                layout.Controls.Add(control,1,row);
            }
        }
    }
}
