// Geometry at z=1 may be clipped before the PS on D3D9. Use a mid-depth
// triangle and test the exact clear value. Native Z writes are disabled.
void main(out float4 color:COLOR0,out float depth:DEPTH) {
    color=1;
    depth=1;
}
