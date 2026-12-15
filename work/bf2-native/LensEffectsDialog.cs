using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.Windows.Forms;

namespace BF2Patcher {
    internal sealed class LensEffectsDialog : Form {
        internal const string WeaponProfileLocation="将配置文件放在武器文件夹的 BF2OE 子目录里，文件名与 .tweak 同名，扩展名为 .ini。例如 xxx.tweak 对应 BF2OE/xxx.ini。";
        static readonly Settings FactoryDefaults=new Settings();
        static readonly string[] ThermalPaletteNames={"白热","黑热","铁红"};

        enum Section { Recognition, Magnification, PostProcess }
        readonly Section section;
        readonly bool recognitionEnabled;
        readonly Control contentArea;

        readonly CheckBox recognition=new CheckBox{Name="lensRegionRecognition",Text="镜片区域识别",AutoSize=true};
        readonly CheckBox magnify=new CheckBox{Name="lensMagnificationEnabled",Text="镜内放大",AutoSize=true};
        readonly CheckBox clip=new CheckBox{Name="lensAdsReticleClip",Text="ADS 准星裁剪",AutoSize=true};
        readonly Label dependency=new Label{Name="lensEffectsDependency",Text="需开启镜片区域识别",AutoSize=true,ForeColor=Color.DarkGoldenrod};
        readonly TabControl tabs=new TabControl{Name="lensEffectsTabs",Dock=DockStyle.Fill};
        readonly List<Control> dependentContent=new List<Control>();
        readonly List<Label> wrappedLabels=new List<Label>();
        readonly Button ok=new Button{Name="lensEffectsOk",Text="确定",DialogResult=DialogResult.OK,AutoSize=true,MinimumSize=new Size(85,32)};
        readonly ToolTip tooltips=new ToolTip();
        readonly Font dialogFont=new Font("Microsoft YaHei UI",10f);

        readonly NumericUpDown extent=Number("lensMaximumComponentExtent",1,85,0,1);
        readonly NumericUpDown region=Number("lensRegionScale",-50,50,0,1);
        readonly NumericUpDown edge=Number("lensSpatialTransition",0,100,0,1);
        readonly NumericUpDown refresh=Number("lensMaskRefresh",1,30,0,1);
        readonly ComboBox resolution=Choice("lensMaskResolution",new[]{"原分辨率","半分辨率（默认）","四分之一分辨率"});
        readonly CheckBox preserve=new CheckBox{Name="lensPreserveDetails",Text="用于放大和镜片后处理",AutoSize=true};
        readonly CheckBox disableMod=new CheckBox{Name="lensDisableModPostProcessZoom",Text="屏蔽",AutoSize=true};

        readonly NumericUpDown magnification=Number("lensMagnification",1.1m,4m,1,0.1m);
        readonly NumericUpDown trigger=Number("lensMinimumMagnification",1m,8m,1,0.1m);
        readonly NumericUpDown coefficient=Number("lensFinalCoefficient",1m,2m,1,0.1m);
        readonly NumericUpDown fovStrength=Number("lensFovStrength",0,100,0,1);
        readonly CheckBox fov=new CheckBox{Name="lensFovCoupling",Text="开启",AutoSize=true};
        readonly Label linkState=new Label{Name="lensLinkState",AutoSize=true,ForeColor=Color.DimGray};
        readonly Button restoreLink=new Button{Name="lensLinkRestore",Text="恢复倍率关联",AutoSize=true};
        GroupBox magnificationSection,fovSection;
        bool syncing;
        int previousRatio,previousCoefficient,previousTrigger;

        readonly ComboBox palette=Choice("lensThermalPalette",ThermalPaletteNames);
        readonly NumericUpDown contrast=Number("lensThermalContrast",50,150,0,5);
        readonly NumericUpDown thermalStrength=Number("lensThermalStrength",50,150,0,5);
        readonly NumericUpDown detail=Number("lensThermalDetail",0,100,0,5);
        readonly CheckBox thermalEnemyOnly=new CheckBox{Name="lensThermalEnemyOnly",Text="只显示敌方",AutoSize=true};
        readonly TextBox enemyColor=new TextBox{Name="lensEnemyHighlightColor",MaxLength=7,Width=82,CharacterCasing=CharacterCasing.Upper};
        readonly Panel swatch=new Panel{Name="lensEnemyHighlightSwatch",Width=24,Height=24,BorderStyle=BorderStyle.FixedSingle};
        readonly Label colorError=new Label{Name="lensEnemyHighlightColorError",Text="请输入六位 RGB 色值，如 #FF4E0E。",AutoSize=true,ForeColor=Color.Firebrick,Visible=false};
        int highlightColor;
        Bitmap markerImage;

        internal LensEffectsDialog(Settings draft,string feature=null) {
            if(feature=="lens-magnification-prototype")section=Section.Magnification;
            else if(feature=="lens-thermal-appearance"||feature=="lens.enemy-highlight-color")section=Section.PostProcess;
            else section=Section.Recognition;
            recognitionEnabled=draft.LensRegionRecognitionEnabled;

            Text=section==Section.Recognition?"镜片区域识别":section==Section.Magnification?"镜内效果-放大":"镜内效果-后处理";
            Font=dialogFont;AutoScaleMode=AutoScaleMode.Dpi;ClientSize=new Size(700,610);MinimumSize=new Size(480,360);
            StartPosition=FormStartPosition.CenterParent;MinimizeBox=false;ShowInTaskbar=false;
            var layout=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=4,Padding=new Padding(12)};
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            Controls.Add(layout);

            if(section==Section.Recognition) {
                var choices=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true,WrapContents=true,Margin=new Padding(0)};
                recognition.Margin=new Padding(3,3,18,3);
                choices.Controls.Add(recognition);choices.Controls.Add(clip);
                layout.Controls.Add(choices,0,0);
                tooltips.SetToolTip(clip,UiLanguage.Translate("手持装备瞄准时，只有识别到镜片才按镜片范围裁剪当前 ADS 准星。"));
                contentArea=tabs;
                BuildRegionPage(AddPage("lensRegionPage","区域与遮罩"));
                BuildMarkerPage(AddPage("lensMarkerPage","手动标记"));
                recognition.CheckedChanged+=(s,e)=>UpdateState();
            } else {
                Panel panel;
                var page=BuildScrollablePage(out panel);
                contentArea=panel;
                if(section==Section.Magnification) {
                    layout.Controls.Add(magnify,0,0);
                    BuildMagnificationPage(page);
                    magnify.CheckedChanged+=(s,e)=>UpdateState();
                    fov.CheckedChanged+=(s,e)=>UpdateState();
                    magnification.ValueChanged+=(s,e)=>UpdateLinkedValues();
                    coefficient.ValueChanged+=(s,e)=>UpdateLinkedValues();
                    trigger.ValueChanged+=(s,e)=>NormalizeTrigger();
                    restoreLink.Click+=(s,e)=>{trigger.Value=LinkedLensTrigger(Ratio(),Coefficient())/1000m;};
                } else {
                    BuildPostProcessPage(page);
                    enemyColor.TextChanged+=(s,e)=>UpdateColor();
                }
            }
            layout.Controls.Add(dependency,0,1);
            layout.Controls.Add(contentArea,0,2);

            var footer=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true,FlowDirection=FlowDirection.RightToLeft,WrapContents=true,Margin=new Padding(0)};
            var cancel=new Button{Name="lensEffectsCancel",Text="取消",DialogResult=DialogResult.Cancel,AutoSize=true,MinimumSize=new Size(85,32)};
            var defaults=new Button{Name="lensEffectsDefaults",Text="恢复默认值",AutoSize=true,MinimumSize=new Size(115,32)};
            footer.Controls.AddRange(new Control[]{cancel,ok,defaults});
            layout.Controls.Add(footer,0,3);
            AcceptButton=ok;CancelButton=cancel;

            contentArea.SizeChanged+=(s,e)=>UpdateWrapWidths();
            defaults.Click+=(s,e)=>LoadValues(new Settings());
            LoadValues(draft);
            UpdateWrapWidths();
        }

        void BuildMagnificationPage(TableLayoutPanel page) {
            var compatibility=Group(page,"模组兼容");
            Row(compatibility,"模组原有后处理内镜放大",disableMod);
            Note(compatibility,"开启镜片区域识别后，即可独立屏蔽模组的 WeaponHud 后处理放大。默认屏蔽，其它后处理和模糊沿用模组设置。");

            var common=Group(page,"倍率与放大范围");
            magnificationSection=(GroupBox)common.Parent;
            Row(common,"镜内放大倍率（×）",magnification);Row(common,"武器放大触发倍率（×）",trigger);
            Row(common,"倍率关联状态",linkState);Row(common,"自动计算触发倍率",restoreLink);
            Row(common,"作用范围缩放（%）",region);Row(common,"内侧过渡宽度（%）",edge);
            Note(common,"默认 0%，不缩放。负值内缩，正值外扩。内侧过渡默认 25%，填 0 关闭渐变。两项只影响放大，不改变热成像、敌人高亮或 ADS 准星裁剪的范围。");
            Note(common,"默认镜内 1.5×、触发 1.6×。调整镜内倍率或最终放大系数时，关联的触发倍率会自动重算。手动设置的触发倍率会保留。");
            Note(common,"触发倍率低于镜内倍率时，FOV 联动停用，符合条件的武器仍可放大。");
            Note(common,WeaponProfileLocation);
            Note(common,"全局镜内放大开关优先。全局开启时，Lens.Magnification 填 1 跳过武器倍率门槛，填 0 禁用本枪放大，留空或省略按全局触发倍率。");

            var fovRows=Group(page,"FOV 联动");
            fovSection=(GroupBox)fovRows.Parent;fovSection.Name="lensFovSection";
            Row(fovRows,"FOV 随动",fov);Row(fovRows,"最终放大系数（×）",coefficient);
            Row(fovRows,"补偿强度（%）",fovStrength);
            Note(fovRows,"默认开启，最终系数 1.1、强度 100%。FOV 联动跟随原生开镜进度。关闭随动或强度为 0 时使用原生 FOV。");
        }

        protected override void OnShown(EventArgs e) {
            Rectangle area=Screen.FromControl(Owner??this).WorkingArea;
            MinimumSize=new Size(Math.Min(MinimumSize.Width,area.Width),Math.Min(MinimumSize.Height,area.Height));
            Size=new Size(Math.Min(Width,area.Width),Math.Min(Height,area.Height));
            Location=new Point(Math.Max(area.Left,Math.Min(Left,area.Right-Width)),Math.Max(area.Top,Math.Min(Top,area.Bottom-Height)));
            base.OnShown(e);
        }

        void BuildRegionPage(TableLayoutPanel page) {
            var display=Group(page,"遮罩与显示");
            Row(display,"镜片尺寸上限（%）",extent);
            tooltips.SetToolTip(extent,UiLanguage.Translate("原始镜片宽高都须在游戏视口短边的此比例内。默认 80%，可设至 85%。"));
            Row(display,"CPU 遮罩刷新间隔（帧）",refresh);Row(display,"CPU 显示遮罩分辨率",resolution);
            Row(display,"保留原镜片细节",preserve);
            tooltips.SetToolTip(preserve,UiLanguage.Translate("保留镜片贴图上的刻线与纹理。激光和枪口火焰由场景效果处理。"));
            Note(display,"CPU 回退默认每 2 帧更新半分辨率遮罩，GPU 路径按当前帧更新。");
            Note(display,"ADS 准星裁剪只作用于当前瞄准准星。没有识别到镜片时，沿用原显示。");
        }

        void BuildPostProcessPage(TableLayoutPanel page) {
            Note(page,WeaponProfileLocation+" Lens.PostProcess 留空或填 0 关闭，填 1 使用热成像，填 2 使用敌人高亮。","lensPostProcessHelp");
            var thermal=Group(page,"热成像");
            AddSpanning(thermal,thermalEnemyOnly);
            tooltips.SetToolTip(thermalEnemyOnly,UiLanguage.Translate("默认开启。勾选后，热成像只高亮识别到的敌方热源。"));
            Row(thermal,"色板",palette);Row(thermal,"背景对比度（%）",contrast);
            Row(thermal,"热源强度（%）",thermalStrength);Row(thermal,"细节强度（%）",detail);
            var defaults=new Settings();
            Note(thermal,String.Format("默认{0}，背景对比度 {1}%，热源强度 {2}%，细节强度 {3}%。",
                ThermalPaletteName(defaults.LensThermalPalette),defaults.LensThermalContrastPercent,
                defaults.LensThermalStrengthPercent,defaults.LensThermalDetailPercent));
            var highlight=Group(page,"敌人高亮");
            var picker=new Button{Text="选择颜色",AutoSize=true};
            picker.Click+=(s,e)=>{
                using(var dialog=new ColorDialog{FullOpen=true,Color=Color.FromArgb(highlightColor|unchecked((int)0xFF000000))})
                    if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK)enemyColor.Text=FormatColor(dialog.Color.ToArgb()&0xFFFFFF);
            };
            var colorControls=new FlowLayoutPanel{AutoSize=true,WrapContents=false,Margin=Padding.Empty};
            colorControls.Controls.AddRange(new Control[]{enemyColor,swatch,picker});
            Row(highlight,"扫描线颜色",colorControls);
            AddNoteLabel(highlight,colorError);
        }

        void BuildMarkerPage(TableLayoutPanel page) {
            var marker=Group(page,"自动识别失败时");
            Note(marker,"1. 复制原镜片 DDS，保留内容和 Alpha 通道。","lensMarkerHelpStep1");
            Note(marker,"2. 在副本名称中加入 BF2OELENS，例如 1p87_BF2OELENS.dds。名称大小写均可。","lensMarkerHelpStep2");
            Note(marker,"MCX 或 SCAR-H 更换主瞄玻璃时，可用 _BF2OELENS_MAIN。MCX 合镜近眼玻璃可用 _BF2OELENS_NEAR。把后缀写在 .dds 前，仅用于对应玻璃的独立材质。","lensMarkerHelpOpticRole");
            Note(marker,"3. 把目标镜片材质的 Texture1 改为副本路径，保持 shader、Technique、Alpha Blend 及其它透明设置。","lensMarkerHelpStep3");
            Note(marker,"4. 把副本放进模型实际加载的资源目录或资源包，重启游戏验证。","lensMarkerHelpStep4");
            var help=new Button{Name="lensMarkerHelpOpenImage",Text="查看标记图例",AutoSize=true};
            EventHandler show=(s,e)=>{using(var dialog=new LensMarkerImageDialog())UiLanguage.ShowDialog(dialog,this);};
            help.Click+=show;
            AddSpanning(marker,help);
            markerImage=LensMarkerIllustration.Read();
            var preview=new PictureBox{Name="lensMarkerHelpPreview",Image=markerImage,SizeMode=PictureBoxSizeMode.Zoom,Cursor=Cursors.Hand};
            preview.Click+=show;
            AddSpanning(marker,preview);
            Action resize=()=>{
                int width=Math.Max(120,Math.Min(640,tabs.DisplayRectangle.Width-SystemInformation.VerticalScrollBarWidth-42));
                preview.Size=new Size(width,Math.Max(1,(int)Math.Round((double)width*markerImage.Height/markerImage.Width)));
            };
            tabs.SizeChanged+=(s,e)=>resize();resize();
            Note(marker,"只为镜片专用材质设置标记。Texture2 公共高光贴图不支持。修改器按当前漫反射采样核对纹理，并继续检查镜片的可见区域、尺寸、遮挡和相机状态。","lensMarkerHelpLimits");
            Note(marker,"游戏中 F9 切换正常与关闭，F8 切换强制诊断。F6 记录性能，F8 模式下 F7 采集识别图片。启动时使用正常模式。","lensGameHotkeys");
        }

        TableLayoutPanel AddPage(string name,string title) {
            Panel body;
            var contents=BuildScrollablePage(out body);
            var page=new TabPage{Text=title,Name=name};
            page.Controls.Add(body);tabs.TabPages.Add(page);
            return contents;
        }

        TableLayoutPanel BuildScrollablePage(out Panel body) {
            body=new Panel{Dock=DockStyle.Fill,AutoScroll=true};
            var contents=CreateTable(1);
            contents.Padding=new Padding(6);
            body.Controls.Add(contents);
            dependentContent.Add(contents);
            return contents;
        }

        static TableLayoutPanel CreateTable(int columns) {
            var table=new TableLayoutPanel{Dock=DockStyle.Top,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,ColumnCount=columns};
            table.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            if(columns==2)table.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            return table;
        }

        static TableLayoutPanel Group(TableLayoutPanel parent,string title) {
            var box=new GroupBox{Text=title,Dock=DockStyle.Top,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,Padding=new Padding(8,20,8,6),Margin=new Padding(3,3,3,8)};
            var rows=CreateTable(2);
            box.Controls.Add(rows);parent.Controls.Add(box,0,AddRow(parent));
            return rows;
        }

        static int AddRow(TableLayoutPanel rows) {
            rows.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            return rows.RowCount++;
        }

        static void Row(TableLayoutPanel rows,string caption,Control control) {
            int index=AddRow(rows);
            var label=new Label{Text=caption,AutoSize=true,Dock=DockStyle.Fill,TextAlign=ContentAlignment.MiddleLeft,Margin=new Padding(3,5,10,5)};
            rows.Controls.Add(label,0,index);
            control.Anchor=AnchorStyles.Left;control.Margin=new Padding(3,5,3,5);
            rows.Controls.Add(control,1,index);
        }

        static void AddSpanning(TableLayoutPanel rows,Control control) {
            rows.Controls.Add(control,0,AddRow(rows));rows.SetColumnSpan(control,rows.ColumnCount);
        }

        void AddNoteLabel(TableLayoutPanel rows,Label label) {
            wrappedLabels.Add(label);
            AddSpanning(rows,label);
        }

        void Note(TableLayoutPanel rows,string text,string name="") {
            AddNoteLabel(rows,new Label{Name=name,Text=text,AutoSize=true,MaximumSize=new Size(610,0),ForeColor=Color.DimGray,Margin=new Padding(3,5,3,8)});
        }

        void UpdateWrapWidths() {
            var limit=new Size(Math.Max(120,contentArea.DisplayRectangle.Width-SystemInformation.VerticalScrollBarWidth-48),0);
            foreach(Label label in wrappedLabels)label.MaximumSize=limit;
        }

        static NumericUpDown Number(string name,decimal min,decimal max,int places,decimal step) {
            return new ClickToEditNumericUpDown{Name=name,Minimum=min,Maximum=max,DecimalPlaces=places,Increment=step,Width=110};
        }

        static ComboBox Choice(string name,string[] items) {
            var control=new ClickToEditComboBox{Name=name,DropDownStyle=ComboBoxStyle.DropDownList,Width=180};
            control.Items.AddRange(items);
            return control;
        }

        internal static string ThermalPaletteName(int index) {
            return index>=0&&index<ThermalPaletteNames.Length?ThermalPaletteNames[index]:index.ToString();
        }

        static string FormatColor(int value) {return "#"+value.ToString("X6",CultureInfo.InvariantCulture);}

        void UpdateColor() {
            int rgb=0;
            string value=enemyColor.Text.StartsWith("#",StringComparison.Ordinal)?enemyColor.Text.Substring(1):enemyColor.Text;
            bool valid=value.Length==6&&Int32.TryParse(value,NumberStyles.AllowHexSpecifier,CultureInfo.InvariantCulture,out rgb);
            if(valid) {
                highlightColor=rgb;
                swatch.BackColor=Color.FromArgb(highlightColor|unchecked((int)0xFF000000));
            }
            ok.Enabled=valid;
            colorError.Visible=!valid;
        }

        int Ratio(){return Permille(magnification);}
        int Coefficient(){return Permille(coefficient);}
        static int Permille(NumericUpDown control){return (int)(Decimal.Round(control.Value,1,MidpointRounding.AwayFromZero)*1000m);}
        internal static int LinkedLensTrigger(int ratio,int coefficient){
            int minimum=FactoryDefaults.LensMinimumMagnificationPermille;
            if(ratio==FactoryDefaults.LensMagnificationPermille&&coefficient==FactoryDefaults.LensFinalMagnificationCoefficientPermille)
                return minimum;
            decimal threshold=Math.Max(1.1m*ratio,1100m*ratio/coefficient);
            return Math.Max(minimum,Math.Min(8000,(int)(Decimal.Ceiling(threshold/100m)*100m)));
        }

        void RememberValues() {
            previousRatio=Ratio();previousCoefficient=Coefficient();previousTrigger=Permille(trigger);
        }

        void NormalizeTrigger() {
            if(syncing)return;
            syncing=true;trigger.Value=Permille(trigger)/1000m;syncing=false;
            RememberValues();UpdateState();
        }

        void UpdateLinkedValues() {
            if(syncing)return;
            bool linked=previousTrigger==LinkedLensTrigger(previousRatio,previousCoefficient);
            syncing=true;magnification.Value=Ratio()/1000m;coefficient.Value=Coefficient()/1000m;
            if(linked)trigger.Value=LinkedLensTrigger(Ratio(),Coefficient())/1000m;
            syncing=false;RememberValues();UpdateState();
        }

        void UpdateState() {
            if(syncing)return;
            bool enabled=section==Section.Recognition?recognition.Checked:recognitionEnabled;
            dependency.Visible=!enabled;
            foreach(Control body in dependentContent)body.Enabled=enabled;
            if(section==Section.Recognition) {
                clip.Enabled=enabled;
            } else if(section==Section.Magnification) {
                magnify.Enabled=enabled;
                bool magnificationActive=enabled&&magnify.Checked;
                magnificationSection.Enabled=magnificationActive;
                fovSection.Enabled=magnificationActive&&trigger.Value>=magnification.Value;
                coefficient.Enabled=fovStrength.Enabled=fov.Checked;
                bool linked=previousTrigger==LinkedLensTrigger(Ratio(),Coefficient());
                linkState.Text=previousTrigger<Ratio()?"自定义，FOV 联动停用":linked?"倍率已关联":"触发倍率自定义";
                restoreLink.Enabled=!linked;
            } else {
                UpdateColor();
            }
        }

        void LoadValues(Settings draft) {
            syncing=true;
            if(section==Section.Recognition) {
                recognition.Checked=draft.LensRegionRecognitionEnabled;
                clip.Checked=draft.LensAdsReticleClipEnabled;
                extent.Value=draft.LensMaximumComponentExtentPercent;
                refresh.Value=draft.LensMaskRefreshFrames;
                resolution.SelectedIndex=draft.LensMaskResolutionMode;preserve.Checked=draft.LensPreserveDetailsEnabled;
            } else if(section==Section.Magnification) {
                region.Value=draft.LensRegionScalePercent;edge.Value=draft.LensSpatialEdgeTransitionPercent;
                magnify.Checked=draft.LensMagnificationPrototypeEnabled;
                disableMod.Checked=draft.LensDisableModPostProcessZoomEnabled;
                magnification.Value=draft.LensMagnificationPermille/1000m;trigger.Value=draft.LensMinimumMagnificationPermille/1000m;
                coefficient.Value=draft.LensFinalMagnificationCoefficientPermille/1000m;fovStrength.Value=draft.LensFovCompensationPercent;
                fov.Checked=draft.LensFovCouplingEnabled;
                RememberValues();
            } else {
                palette.SelectedIndex=draft.LensThermalPalette;contrast.Value=draft.LensThermalContrastPercent;
                thermalStrength.Value=draft.LensThermalStrengthPercent;detail.Value=draft.LensThermalDetailPercent;
                thermalEnemyOnly.Checked=draft.LensThermalEnemyOnly;
                enemyColor.Text=FormatColor(draft.LensEnemyHighlightColor);
            }
            syncing=false;
            UpdateState();
        }

        public void CopyTo(Settings draft) {
            if(section==Section.Recognition) {
                draft.LensRegionRecognitionEnabled=recognition.Checked;
                draft.LensAdsReticleClipEnabled=clip.Checked;
                draft.LensMaximumComponentExtentPercent=(int)extent.Value;
                draft.LensMaskRefreshFrames=(int)refresh.Value;
                draft.LensMaskResolutionMode=resolution.SelectedIndex;draft.LensPreserveDetailsEnabled=preserve.Checked;
            } else if(section==Section.Magnification) {
                draft.LensRegionScalePercent=(int)region.Value;draft.LensSpatialEdgeTransitionPercent=(int)edge.Value;
                draft.LensMagnificationPrototypeEnabled=magnify.Checked;
                draft.LensDisableModPostProcessZoomEnabled=disableMod.Checked;
                draft.LensMagnificationPermille=Ratio();draft.LensMinimumMagnificationPermille=Permille(trigger);
                draft.LensFinalMagnificationCoefficientPermille=Coefficient();draft.LensFovCompensationPercent=(int)fovStrength.Value;
                draft.LensFovCouplingEnabled=fov.Checked;
            } else {
                draft.LensThermalPalette=palette.SelectedIndex;draft.LensThermalContrastPercent=(int)contrast.Value;
                draft.LensThermalStrengthPercent=(int)thermalStrength.Value;draft.LensThermalDetailPercent=(int)detail.Value;
                draft.LensThermalEnemyOnly=thermalEnemyOnly.Checked;
                draft.LensEnemyHighlightColor=highlightColor;
            }
        }

        protected override void Dispose(bool disposing) {
            base.Dispose(disposing);
            if(disposing){
                if(markerImage!=null)markerImage.Dispose();
                tooltips.Dispose();dialogFont.Dispose();
            }
        }
    }
}
