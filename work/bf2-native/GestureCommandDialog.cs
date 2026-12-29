using System;
using System.Drawing;
using System.IO;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace BF2Patcher {
    // GSP1 and GSP2 rows follow GestureCommandNames. Disabled rows use the EXE settings.
    internal sealed class GestureCommandDialog : Form {
        const string Relative="BF2OE/resources/GestureParameters.bin";
        const int SizeBytes=136;
        static readonly string[] Names={"跟着我","收到","感谢","发现敌人","前进","否定","请求支援","请求搭载","医疗兵","抱歉","请求弹药"};
        readonly ComboBox command=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Width=218};
        readonly CheckBox custom=new CheckBox{Text="为这条指令单独设置",AutoSize=true};
        readonly CheckBox fit=new CheckBox{Text="根据当前持枪位置向左避让",AutoSize=true};
        readonly NumericUpDown[] values=new NumericUpDown[6];
        readonly Label timing=new Label{Width=515,Height=30};
        readonly int[] defaults;
        readonly InstallationBinding binding;
        readonly FileSnapshot before;
        readonly byte[] data;
        int selected=-1;
        bool loading;
        const int WeaponBytes=102, MaxWeapons=256, Limit=SizeBytes+WeaponBytes*MaxWeapons;
        readonly ListBox weapons=new ListBox{Width=327,Height=137,HorizontalScrollbar=true};
        readonly TextBox template=new TextBox{Width=200,MaxLength=95};
        readonly NumericUpDown[] delta={GestureParameterDialog.Axis(),GestureParameterDialog.Axis(),GestureParameterDialog.Axis()};
        readonly Label effective=new Label{Width=330,Height=60};
        readonly Label summary=new Label{Width=510,Height=25};
        readonly Button remove=new Button{Width=320,Height=30,Text="移除选中武器的偏移"};
        readonly Dictionary<string,short[]> profiles=new Dictionary<string,short[]>(StringComparer.OrdinalIgnoreCase);
        bool selecting;
        static string T(string text){return UiLanguage.Translate(text);}
        static int Overrides(byte[] bytes){
            int count=0;
            for(int i=4;i<SizeBytes;i+=12)if(bytes[i]==1)count++;
            return count;
        }
        internal static string Summary(InstallationBinding installation){
            if(installation==null)return "";
            try{
                byte[] input;
                WindowsFileOps.Read(WindowsFileOps.ValidateRelative(installation,Relative,true),Limit,out input);
                var bytes=Decode(input);
                return String.Format(T("独立设置：{0} 条指令，{1} 把武器"),Overrides(bytes),(bytes.Length-SizeBytes)/WeaponBytes);
            }catch(IOException){return T("请检查独立参数文件");}
             catch(InvalidDataException){return T("请检查独立参数文件");}
             catch(UnauthorizedAccessException){return T("无法读取独立参数文件");}
             catch(System.ComponentModel.Win32Exception){return T("无法读取独立参数文件");}
        }
        static bool ValidName(string name){
            return name.Length>0&&name.Length<=95&&name.Trim()==name&&name.All(c=>c>=32&&c<=126);
        }
        static void ReadWeapons(byte[] bytes,Dictionary<string,short[]> result){
            for(int i=SizeBytes;i<bytes.Length;i+=WeaponBytes){
                int length=bytes[i];
                if(length<1||length>95||Enumerable.Range(1,length).Any(j=>bytes[i+j]>126))
                    throw new InvalidDataException(T("武器模板名无效或重复。"));
                string key=Encoding.ASCII.GetString(bytes,i+1,length);
                if(!ValidName(key)||result.ContainsKey(key))throw new InvalidDataException(T("武器模板名无效或重复。"));
                var row=new short[3];
                for(int j=0;j<3;j++){
                    row[j]=BitConverter.ToInt16(bytes,i+96+2*j);
                    if(Math.Abs((int)row[j])>300)throw new InvalidDataException(T("指令参数超出范围，未覆盖原文件。"));
                }
                result.Add(key,row);
            }
        }
        byte[] Encode(){
            byte[] bytes=new byte[SizeBytes+WeaponBytes*profiles.Count];
            Array.Copy(data,bytes,SizeBytes);
            bytes[3]=(byte)(profiles.Count==0?'1':'2');
            int at=SizeBytes;
            foreach(var item in profiles.OrderBy(x=>x.Key,StringComparer.OrdinalIgnoreCase)){
                bytes[at]=(byte)item.Key.Length;
                Encoding.ASCII.GetBytes(item.Key).CopyTo(bytes,at+1);
                for(int i=0;i<3;i++)BitConverter.GetBytes(item.Value[i]).CopyTo(bytes,at+96+2*i);
                at+=WeaponBytes;
            }
            return bytes;
        }
        void RefreshPreview(){
            if(loading||selecting||selected<0)return;
            Store();
            summary.Text=String.Format(T("独立设置：{0} 条指令，{1} 把武器"),Overrides(data),profiles.Count);
            var key=weapons.SelectedItem as string;
            var xyz=new decimal[3];
            for(int j=0;j<3;j++){
                if(key!=null)profiles[key][j]=(short)(delta[j].Value*10);
                xyz[j]=Math.Min(30m,Math.Max(-30m,values[j+2].Value+(key!=null?delta[j].Value:0)));
            }
            effective.Text=String.Format(T("合并位置（厘米，随动和避让前）\r\nX {0:0.0}    Y {1:0.0}    Z {2:0.0}"),xyz[0],xyz[1],xyz[2]);
        }
        void SelectWeapon(){
            selecting=true;
            string name=weapons.SelectedItem as string;
            remove.Enabled=name!=null;
            for(int j=0;j<3;j++){
                delta[j].Enabled=name!=null;
                delta[j].Value=name==null?0:profiles[name][j]/10m;
            }
            selecting=false;RefreshPreview();
        }
        void AddWeapon(){
            string name=template.Text.Trim();
            if(!ValidName(name)||profiles.ContainsKey(name)||profiles.Count>=MaxWeapons){
                UiLanguage.MessageBox(this,T("请填写不重复的英文武器模板名，最多保存 256 把武器。"));return;
            }
            profiles.Add(name,new short[3]);
            weapons.SelectedIndex=weapons.Items.Add(name);template.Clear();
        }
        void WeaponControls(){
            var right=new FlowLayoutPanel{Location=new Point(556,14),Size=new Size(350,575),FlowDirection=FlowDirection.TopDown,WrapContents=false};
            Controls.Add(right);
            right.Controls.Add(new Label{Width=335,Height=70,Text="武器偏移对所有指令生效。填写模板名，\r\n例如 USRIF_M16A2，不区分大小写。\r\n与左侧位置相加，每轴合计限 ±30 厘米。"});
            var add=new Button{Text="添加武器",Width=114,Height=30};
            var line=new FlowLayoutPanel{Width=332,Height=38,WrapContents=false};
            line.Controls.AddRange(new Control[]{template,add});right.Controls.Add(line);
            right.Controls.Add(weapons);
            string[] labels={"X  左右（厘米）","Y  上下（厘米）","Z  前后（厘米）"};
            for(int j=0;j<3;j++){
                var row=new FlowLayoutPanel{Width=332,Height=36,WrapContents=false};
                row.Controls.Add(new Label{Text=labels[j],Width=190,Height=28,TextAlign=ContentAlignment.MiddleLeft});
                row.Controls.Add(delta[j]);right.Controls.Add(row);
                delta[j].ValueChanged+=(s,e)=>RefreshPreview();
            }
            right.Controls.Add(effective);right.Controls.Add(remove);
            foreach(string key in profiles.Keys)weapons.Items.Add(key);
            weapons.SelectedIndexChanged+=(s,e)=>SelectWeapon();
            add.Click+=(s,e)=>AddWeapon();
            remove.Click+=(s,e)=>{
                string key=weapons.SelectedItem as string;
                if(key==null)return;
                profiles.Remove(key);weapons.Items.Remove(key);SelectWeapon();
            };
            if(weapons.Items.Count>0)weapons.SelectedIndex=0;else SelectWeapon();
        }


        internal static void Open(IWin32Window owner,InstallationBinding binding,int[] defaults){
            try{
                using(var dialog=new GestureCommandDialog(binding,defaults))UiLanguage.ShowDialog(dialog,owner);
            }catch(Exception ex){Error(owner,ex);}
        }
        static void Error(IWin32Window owner,Exception ex){
            UiLanguage.MessageBox(owner,ex.Message,"指令参数读写失败",MessageBoxButtons.OK,MessageBoxIcon.Error);
        }
        internal static byte[] Decode(byte[] bytes,Dictionary<string,short[]> target=null){
            if(bytes==null){
                bytes=new byte[SizeBytes];
                BitConverter.GetBytes(0x31505347).CopyTo(bytes,0);
                return bytes;
            }
            int magic=bytes.Length>=4?BitConverter.ToInt32(bytes,0):0;
            bool original=bytes.Length==SizeBytes&&magic==0x31505347;
            bool extended=magic==0x32505347&&bytes.Length>=SizeBytes&&bytes.Length<=Limit&&(bytes.Length-SizeBytes)%WeaponBytes==0;
            if(!original&&!extended)
                throw new InvalidDataException(UiLanguage.Translate("无法识别指令参数文件，未覆盖原文件。"));
            ReadWeapons(bytes,target??new Dictionary<string,short[]>(StringComparer.OrdinalIgnoreCase));
            for(int i=4;i<SizeBytes;i+=12){
                bool valid=bytes[i]<=1&&bytes[i+1]<=40&&bytes[i+2]<=40&&bytes[i+3]<=100&&bytes[i+4]<=1&&bytes[i+5]==0;
                for(int j=0;j<3;j++)valid&=Math.Abs((int)BitConverter.ToInt16(bytes,i+6+j*2))<=300;
                if(!valid)throw new InvalidDataException(UiLanguage.Translate("指令参数超出范围，未覆盖原文件。"));
            }
            return bytes;
        }
        GestureCommandDialog(InstallationBinding binding,int[] defaults){
            this.binding=binding;this.defaults=defaults;
            byte[] input;
            before=WindowsFileOps.Read(WindowsFileOps.ValidateRelative(binding,Relative,true),Limit,out input);
            data=Decode(input,profiles);
            Text="手势指令与武器设置";ClientSize=new Size(916,602);StartPosition=FormStartPosition.CenterParent;
            FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=MinimizeBox=false;Font=new Font("Microsoft YaHei UI",10);
            var panel=new FlowLayoutPanel{Size=new Size(552,600),Padding=new Padding(14),FlowDirection=FlowDirection.TopDown,WrapContents=false};
            Controls.Add(panel);
            foreach(string name in Names)command.Items.Add(name);
            GestureParameterDialog.Add(panel,"轮盘指令",command);
            panel.Controls.Add(custom);panel.Controls.Add(summary);
            string[] labels={"进入过渡（毫秒）","退出过渡（毫秒）","左右 X（+右 / −左，厘米）","上下 Y（+上 / −下，厘米）","前后 Z（+前 / −后，厘米）","行走随动强度（%）"};
            for(int i=0;i<values.Length;i++){
                var box=values[i]=i>=2&&i<=4?GestureParameterDialog.Axis():i==5?new ClickToEditNumericUpDown{Minimum=0,Maximum=100,Width=110}:GestureParameterDialog.Transition();
                GestureParameterDialog.Add(panel,labels[i],box);
                if(i<2)box.ValueChanged+=(s,e)=>UpdateTime();
            }
            panel.Controls.Add(fit);panel.Controls.Add(timing);
            panel.Controls.Add(new Label{Width=515,Height=102,Text="同一指令的随机动作共用参数。取消勾选可恢复全局设置。\r\n随动默认 50%，0 关闭。避让最多向左调整 5.5 厘米。\r\n保存会直接写入所选游戏的独立参数文件，下次触发时生效。\r\n全局设置仍需回到主界面应用。"});
            var buttons=new FlowLayoutPanel{Width=520,Height=45};
            var reset=new Button{Text="清空全部独立设置",Width=175,Height=33};
            var save=new Button{Text="保存独立设置",Width=180,Height=33};
            var cancel=new Button{Text="取消",Width=112,Height=33,DialogResult=DialogResult.Cancel};
            buttons.Controls.AddRange(new Control[]{reset,save,cancel});panel.Controls.Add(buttons);
            command.SelectedIndexChanged+=(s,e)=>{Store();selected=command.SelectedIndex;LoadRow();};
            WeaponControls();
            foreach(var box in values)box.ValueChanged+=(s,e)=>RefreshPreview();
            custom.CheckedChanged+=(s,e)=>{if(!loading){EnableFields();RefreshPreview();}};
            reset.Click+=(s,e)=>ClearOverrides();
            save.Click+=(s,e)=>{try{Store();using(new InstallationLock(binding))Publish();DialogResult=DialogResult.OK;}catch(Exception ex){Error(this,ex);}};
            CancelButton=cancel;command.SelectedIndex=0;
        }
        void ClearOverrides(){
            loading=true;
            weapons.Items.Clear();profiles.Clear();template.Clear();
            Array.Clear(data,4,SizeBytes-4);
            SelectWeapon();LoadRow();
        }
        void EnableFields(){
            foreach(var box in values)box.Enabled=custom.Checked;
            fit.Enabled=custom.Checked;timing.Enabled=custom.Checked;
            if(!custom.Checked)ShowDefaults();
        }
        void UpdateTime(){timing.Text=GestureParameterDialog.Timing(GestureParameterDialog.Ticks(values[0]),GestureParameterDialog.Ticks(values[1]));}
        void ShowDefaults(){
            for(int i=0;i<5;i++)values[i].Value=i<2?defaults[i]*10:defaults[i]/10m;
            values[5].Value=50;fit.Checked=true;UpdateTime();
        }
        void LoadRow(){
            loading=true;
            int at=4+selected*12;
            custom.Checked=data[at]!=0;
            if(custom.Checked){
                values[0].Value=data[at+1]*10;values[1].Value=data[at+2]*10;values[5].Value=data[at+3];fit.Checked=data[at+4]!=0;
                for(int j=0;j<3;j++)values[j+2].Value=BitConverter.ToInt16(data,at+6+2*j)/10m;
            }
            EnableFields();UpdateTime();loading=false;RefreshPreview();
        }
        void Store(){
            if(selected<0)return;
            int at=4+selected*12;
            if(!custom.Checked){Array.Clear(data,at,12);return;}
            data[at]=1;data[at+1]=(byte)GestureParameterDialog.Ticks(values[0]);data[at+2]=(byte)GestureParameterDialog.Ticks(values[1]);
            data[at+3]=(byte)values[5].Value;data[at+4]=(byte)(fit.Checked?1:0);
            for(int j=0;j<3;j++)BitConverter.GetBytes((short)(values[j+2].Value*10)).CopyTo(data,at+6+2*j);
        }
        void Publish(){
            WindowsFileOps.EnsureDirectory(binding,"BF2OE/resources");
            string path=WindowsFileOps.ValidateRelative(binding,Relative,true);
            byte[] output=Encode();
            string stage=path+"."+Guid.NewGuid().ToString("N")+".tmp";
            try{
                using(var stream=new FileStream(stage,FileMode.CreateNew,FileAccess.Write,FileShare.None))stream.Write(output,0,output.Length);
                WindowsFileOps.RequireMatch(path,before,Limit);
                if(before.Exists)File.Replace(stage,path,null);else File.Move(stage,path);
            }finally{if(File.Exists(stage))File.Delete(stage);}
        }
    }
}
