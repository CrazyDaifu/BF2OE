using System;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace BF2Patcher
{
    internal sealed class ClickToEditNumericUpDown : NumericUpDown
    {
        readonly WheelEditGate wheel;

        public ClickToEditNumericUpDown()
        {
            wheel = new WheelEditGate(this);
            foreach (Control child in Controls)
                child.MouseDown += wheel.MouseDown;
        }

        protected override void WndProc(ref Message message)
        {
            if (wheel == null || !wheel.Block(ref message))
                base.WndProc(ref message);
        }
    }

    internal sealed class ClickToEditComboBox : ComboBox
    {
        readonly WheelEditGate wheel;

        public ClickToEditComboBox()
        {
            wheel = new WheelEditGate(this);
        }

        protected override void WndProc(ref Message message)
        {
            if (wheel == null || !wheel.Block(ref message))
                base.WndProc(ref message);
        }
    }

    internal sealed class WheelEditGate
    {
        const int MouseWheelMessage = 0x020A;
        readonly Control editor;
        bool armed;

        public WheelEditGate(Control editor)
        {
            this.editor = editor;
            editor.MouseDown += MouseDown;
            editor.Leave += (sender, e) => armed = false;
            editor.EnabledChanged += (sender, e) => armed = false;
        }

        public void MouseDown(object sender, MouseEventArgs e)
        {
            if (e.Button == MouseButtons.Left)
                armed = true;
        }

        public bool Block(ref Message message)
        {
            if (message.Msg != MouseWheelMessage)
                return false;

            int position = unchecked((int)message.LParam.ToInt64());
            var screenPoint = new Point(unchecked((short)position), unchecked((short)(position >> 16)));
            if (armed && editor.ContainsFocus && editor.RectangleToScreen(editor.ClientRectangle).Contains(screenPoint))
                return false;

            for (Control parent = editor.Parent; parent != null; parent = parent.Parent)
            {
                var page = parent as ScrollableControl;
                if (page == null || !page.AutoScroll || (!page.VerticalScroll.Visible && !page.HorizontalScroll.Visible))
                    continue;
                SendMessage(page.Handle, message.Msg, message.WParam, message.LParam);
                break;
            }
            message.Result = IntPtr.Zero;
            return true;
        }

        [DllImport("user32.dll", ExactSpelling = true, EntryPoint = "SendMessageW")]
        static extern IntPtr SendMessage(IntPtr window, int message, IntPtr wParam, IntPtr lParam);
    }
}
