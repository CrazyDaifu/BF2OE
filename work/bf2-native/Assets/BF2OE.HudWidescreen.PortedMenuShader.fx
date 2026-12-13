#line 2 "PortedMenuShader.fx"

float4x4 mWorld : matWORLD;
float4x4 mView : matVIEW;
float4x4 mProj : matPROJ;


bool bAlphaBlend : ALPHABLEND		= false;
dword dwSrcBlend : SRCBLEND		= D3DBLEND_INVSRCALPHA;
dword dwDestBlend : DESTBLEND		= D3DBLEND_SRCALPHA;

bool bAlphaTest : ALPHATEST		= false;
dword dwAlphaFunc : ALPHAFUNC		= D3DCMP_GREATER;
dword dwAlphaRef : ALPHAREF		= 0;

dword dwZEnable : ZMODE			= D3DZB_TRUE;
dword dwZFunc : ZFUNC			= D3DCMP_LESSEQUAL;
bool bZWriteEnable : ZWRITEENABLE	= true;

texture texture0: TEXLAYER0;
texture texture1: TEXLAYER1;

sampler sampler0Clamp = sampler_state { Texture = (texture0); AddressU = CLAMP; AddressV = CLAMP; MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; };
sampler sampler1Clamp = sampler_state { Texture = (texture1); AddressU = CLAMP; AddressV = CLAMP; MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; };
sampler sampler1Wrap = sampler_state { Texture = (texture1); AddressU = WRAP; AddressV = WRAP; MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; };

// 21:9 vs 16:12
// float fAspectComp = 9.0/16.0;
// int fChatOffset = 115;
// int indiMask = 18;
// 12:9 vs 16:9
float fAspectComp = 12.0/16.0;
int fChatOffset = 0;
int indiMask = 21;
float colVar = 0.02;
float texVar = 0.05;
float rotVar = 0.04;
float divGrayscale = 3.0;
float grayVar = 0.03;

// vs para
float3 		textRedIn 		= float3(0.99, 0.39, 0.39);
float3 		textRedCol 		= float3(0.99, 0, 0);

float3 		unitRedIn		= float3(0.86, 0.10, 0.09);
float3 		scanRedIn		= float3(0.96, 0.02, 0.02);
float3 		unitRedCol		= float3(0.95, 0, 0);

float3 		textOrangeIn 	= float3(0.99, 0.64, 0.17);
float3 		textOrangeCol 	= float3(0.98, 0, 0);

float3 		textBlueIn 		= float3(0.02, 0.71, 0.94);
float3 		cmdOrangeIn 	= float3(0.76, 0.22, 0.20);
float3 		textBlueCol 	= float3(0, 0, 0.99);

float3 		unitBlueIn 		= float3(0.25, 0.55, 0.88);
float3 		unitBlueCol 	= float3(0, 0, 0.96);

float3 		generalGreenIn	= float3(0.44, 0.88, 0.35);
float3 		generalGreenCol	= float3(0, 0.99, 0);

float3 		textYellowIn 	= float3(0.96, 0.82, 0.25);
float3 		textYellowCol 	= float3(0.97, 0, 0);

float3 		unitYellowIn 	= float3(1, 0.99, 0);
float3 		textTangerieIn 	= float3(0.95, 0.71, 0.05);
float3 		unitYellowCol 	= float3(0.96, 0, 0);

float3 		textGrayIn 		= float3(0.81, 0.15, 0.7);
float3 		textGrayCol 	= float3(0, 0, 0.98);

// ps para

float3 		red2bluePara1 	= float3(1.51, -0.45, 0.87);
float2 		red2bluePara2 	= float2(0.17, 0.59);

float3 		blue2redPara1 	= float3(-0.14, 1.1, 1.15);
float3 		blue2redPara2 	= float3(-0.21, 1.71, -1.01);

float3 		otherBlue1In 	= float3(1, 0.6, 0);
float3 		otherBlue2In 	= float3(0.39, 0.6, 0.98);

float4 		cmdblue2redPara = float4(2.47, -1.54, 1.79, -0.76);

float4 		blue2greenPara 	= float4(0.74, 0.26, 0.67, 0.39);

float4 		gray2greenPara 	= float4(0.93, 0.08, -0.27, 0.31);

float3 		cmdTangerieIn 	= float3(0.8, 0.76, 0.22);

float3 		cmdPurpleIn 	= float3(0.79, 0.2, 0.95);
float4 		purple2bluePara = float4(1.2, -0.45, 0.56, 0.42);


struct APP2VS
{
	float4	Pos : POSITION;
	float4	Col : COLOR;
	float2	Tex : TEXCOORD0;
	float2	Tex2 : TEXCOORD1;

};

struct VS2PS
{
	float4	Pos : POSITION;
	float4	Col : COLOR;
	float2	Tex : TEXCOORD0;
	float2	Tex2 : TEXCOORD1;

};

VS2PS vsFFP(APP2VS indata)
{
	VS2PS outdata;
	
	float4x4 mWVP = mWorld * mView * mProj;
	outdata.Pos = mul(indata.Pos, mWVP);
	outdata.Col = indata.Col;
	
 	outdata.Tex = indata.Tex;
 	outdata.Tex2 = indata.Tex2;

 	// for commander lines
 	// outdata.Col.a = 0;

	return outdata;
}

float4 transInputCol(in float4 InputCol)
{

	//saves variable to use outdata
	//Text Red
	if ((abs(InputCol.r - textRedIn.r) <= colVar) &&		
		(abs(InputCol.g - textRedIn.g) <= colVar) &&
			(abs(InputCol.b - textRedIn.b) <= colVar))  {
				InputCol.rgb = textRedCol;
				InputCol.a = 0.49;
	}

	// Unit Red & Scanned Red & Cmd Object Red
	else if (((abs(InputCol.r - unitRedIn.r) <= colVar) &&		
		(abs(InputCol.g - unitRedIn.g) <= colVar) &&
			(abs(InputCol.b - unitRedIn.b) <= colVar)) 
		|| ((abs(InputCol.r - scanRedIn.r) <= colVar) &&		
		(abs(InputCol.g - scanRedIn.g) <= colVar) &&
			(abs(InputCol.b - scanRedIn.b) <= colVar)) 
		// pure red
		|| ((InputCol.r - InputCol.g - InputCol.b ) == 1)) {
				InputCol.rgb = unitRedCol;
	}


	// Text Orange
	else if ((abs(InputCol.r - textOrangeIn.r) <= colVar) &&		
		(abs(InputCol.g - textOrangeIn.g) <= colVar) &&
			(abs(InputCol.b - textOrangeIn.b) <= colVar))  {
				InputCol.rgb = textOrangeCol;
				InputCol.a = 0.49;
	}


	// Text Blue 
	else if ((abs(InputCol.r - textBlueIn.r) <= colVar) &&		
		(abs(InputCol.g - textBlueIn.g) <= colVar) &&
			(abs(InputCol.b - textBlueIn.b) <= colVar)) {
				InputCol.rgb = textBlueCol;
				InputCol.a = 0.49;
	}
	// & Cmd Icon Red & Cmd Icon/Line Orange
	else if ((abs(InputCol.r - cmdOrangeIn.r) <= colVar) &&		
		(abs(InputCol.g - cmdOrangeIn.g) <= colVar) &&
			(abs(InputCol.b - cmdOrangeIn.b) <= colVar)) {
				InputCol.rgb = textBlueCol;
	}

	// Unit Blue Dont mix!!!!
	else if ((abs(InputCol.r - unitBlueIn.r) <= colVar) &&		
		(abs(InputCol.g - unitBlueIn.g) <= colVar) &&
			(abs(InputCol.b - unitBlueIn.b) <= colVar))  {
				InputCol.rgb = unitBlueCol;
	}
	// Text & Unit Green
	else if ((abs(InputCol.r - generalGreenIn.r) <= colVar) &&		
		(abs(InputCol.g - generalGreenIn.g) <= colVar) &&
			(abs(InputCol.b - generalGreenIn.b) <= colVar)) {
				//InputCol.r = 1;
				//InputCol.g = 1;
				//InputCol.b = 0.25;
				InputCol.rgb = generalGreenCol;
				InputCol.a = 0.49;
	}

	// Text Yellow for Command
	else if ((abs(InputCol.r - textYellowIn.r) <= colVar) &&		
		(abs(InputCol.g - textYellowIn.g) <= colVar) &&
			(abs(InputCol.b - textYellowIn.b) <= colVar))  {
				InputCol.rgb = textYellowCol;
				InputCol.a = 0.49;
	}

	// Unit Yellow & Text tangerie for Promotion
	else if (((abs(InputCol.r - unitYellowIn.r) <= colVar) &&		
		(abs(InputCol.g - unitYellowIn.g) <= colVar) &&
			(abs(InputCol.b - unitYellowIn.b) <= colVar)) 
		|| ((abs(InputCol.r - textTangerieIn.r) <= colVar) &&		
		(abs(InputCol.g - textTangerieIn.g) <= colVar) &&
			(abs(InputCol.b - textTangerieIn.b) <= colVar)) ) {
				InputCol.rgb = unitYellowCol;
				InputCol.a = 0.49;
	}

	// Text Gray, not in kill list
	else if ((abs(InputCol.r - textGrayIn.r) <= colVar) &&		
		(abs(InputCol.g - textGrayIn.r) <= colVar) &&
			(abs(InputCol.b - textGrayIn.r) <= colVar))  {
				InputCol.rgb = textGrayCol;
				InputCol.a = 0.49;
				// InputCol.a = 0.49;
	}

	// #NO OUTLINE IN MS NOW#Text Black Line  0.15 0.15 0.15
	//else if ((abs(InputCol.r - textGrayIn.g) <= colVar) &&		
		//(abs(InputCol.g - textGrayIn.g) <= colVar) &&
			//(abs(InputCol.b - textGrayIn.g) <= colVar)) {
		// out as transparent
		//InputCol.a *= 0;
	//}

	return InputCol;
}

//***********For CHAT LIST***********
// BF2OE P2 RESEARCH: live effect profile plus projection-derived gate.
// Non-const and used by VS: retain reflection for native GetFloat pairing.
float BF2OEHudCompatProfile = 495.25;
// Proven canonical HUD uses D3DXMatrixOrthoLH(C,600,.01,1.01).
// Only diagonal and transpose-invariant shape checks are used.
float BF2OE_NativeHudScale()
{
    if (BF2OEHudCompatProfile != 495.25)
        return 0.0;
    bool shape = abs(mProj._22 - (2.0 / 600.0)) < 0.0000001
        && abs(mProj._33 - 1.0) < 0.00001
        && abs(mProj._44 - 1.0) < 0.00001
        && abs(mProj._12) < 0.000001 && abs(mProj._13) < 0.000001
        && abs(mProj._14) < 0.000001 && abs(mProj._21) < 0.000001
        && abs(mProj._23) < 0.000001 && abs(mProj._24) < 0.000001
        && abs(mProj._31) < 0.000001 && abs(mProj._32) < 0.000001
        && abs(mProj._41) < 0.000001 && abs(mProj._42) < 0.000001;
    bool depthShape = (abs(mProj._34) < 0.000001 && abs(mProj._43 + 0.01) < 0.000001)
        || (abs(mProj._43) < 0.000001 && abs(mProj._34 + 0.01) < 0.000001);
    float invScale = 400.0 * mProj._11; // 800/C, diagonal invariant to transpose.
    // 800 fallback (also native 4:3) and unfamiliar/wider-than-2400 canvases
    // remain EXACT legacy behavior. Ordered bounds also reject NaN/Inf.
    if (shape && depthShape && invScale >= (1.0 / 3.0) && invScale < 0.999999)
        return 1.0 / invScale;
    return 0.0;
}

VS2PS vsFFPChat(APP2VS indata)
{
	VS2PS outdata;
    float bf2oeHudScale = BF2OE_NativeHudScale();
    float4 bf2oeNativePos = indata.Pos;
    bool bf2oeKeepLegacyScreen = (indata.Col.a == 0.01);
	
	float4x4 mWVP = mWorld * mView * mProj;
	//indata.Pos.y /= fAspectComp;

	if (indata.Col.a == 0.01) {
		// does not affect pos if alpha 0.01, for markers
		indata.Col.a = 1;
	}
	else {
		indata.Pos.x *= fAspectComp;
	}

	outdata.Col = transInputCol(indata.Col);


	// only in a very distant menu area
	// and with 0.49 not move the chat type shadow
	// 400 here means fullscreen for 0.75 multiplied above
	if ((outdata.Col.a == 0.49) && (indata.Pos.x < -400)) {
        bf2oeKeepLegacyScreen = true;
	//kill list
		if (indata.Pos.y < -200) {
			// 565+375
			indata.Pos.y += 25;
			indata.Pos.x += 1070;
			indata.Pos.y -= 800;
			indata.Pos.x -= fChatOffset;
		}
	//team radio
		else if (indata.Pos.y < 0) {
			// 65+375
			indata.Pos.y -= 105;
			indata.Pos.x += 455;
			indata.Pos.y -= 800;
			indata.Pos.x -= 2 * fChatOffset;
		}
	//command
		else if (indata.Pos.y > 210) {
			// 65+375
			indata.Pos.x += 455;
			indata.Pos.y -= 250;
			indata.Pos.y -= 800;
			indata.Pos.x -= fChatOffset-5;
			// smaller text
			indata.Pos.x *= 0.85;
			indata.Pos.y *= 0.85;
			indata.Pos.x -= 70;
			indata.Pos.y -= 287;
			

		}

	}

	// for normalized rot nodes!!!
	//to put node into rot process: ypos-= 800 in ms
	if (indata.Pos.y < -500) {
        bf2oeKeepLegacyScreen = true;
	// center point 0 -800
	// got negative rotvar(upwards) when in up quadrant, positive in down quadrant(downwards)
	float rotVar = 0.08 * (indata.Pos.y + 800) / 300;
	// left-up node and left-down node 
		if (indata.Pos.x < 0)  {
			indata.Pos.y -= rotVar * (indata.Pos.x + 400);
			indata.Pos.y += 800;
		}
	// right-up node and right-down node 
		else if (indata.Pos.x >= 0)  {
			indata.Pos.y -= rotVar * (400 - indata.Pos.x);
			indata.Pos.y += 800;
		}
	}


	outdata.Col.a = indata.Col.a;

	outdata.Pos = mul(indata.Pos, mWVP); // exact old route if gate is closed
    if (bf2oeHudScale > 0.0) {
        if (bf2oeKeepLegacyScreen)
            outdata.Pos.x *= bf2oeHudScale;
        else
            outdata.Pos = mul(bf2oeNativePos, mWVP);
    }

 	outdata.Tex = indata.Tex;
	outdata.Tex2 = indata.Pos;

	return outdata;
}

//***********For Masked Map***********
VS2PS vsFFPMasked(APP2VS indata)
{
	VS2PS outdata;
	
	float4x4 mWVP = mWorld * mView * mProj;
	//indata.Pos.y /= fAspectComp;
	// Unknown projection or 800 fallback retains the complete original path.
    if (BF2OE_NativeHudScale() <= 0.0)
        indata.Pos.x *= fAspectComp;
	outdata.Pos = mul(indata.Pos, mWVP);

	//outdata.Col = indata.Col;
	outdata.Col =transInputCol(indata.Col);
	outdata.Col.a = indata.Col.a;
	
 	outdata.Tex = indata.Tex;
	outdata.Tex2 = indata.Tex2;

	return outdata;
}



float4 psQuadWTexNoTex(VS2PS indata) : COLOR
{
	return indata.Col;	
}


float4 transTexCol(in float4 indataCol, in float4 texcol)
{	
	// for fonts bg
	if ((texcol.x + texcol.y + texcol.z) == 0) {
		texcol.w *= indataCol.a;

		return texcol;
	}

	// received text red  0.99 0 0 
	else if ((indataCol.r - indataCol.g - indataCol.b ) == 0.99) {
		//red texture to blue
		if (texcol.x > texcol.z) {
			texcol.x = red2bluePara1.x * texcol.y + red2bluePara1.y;
			texcol.y = red2bluePara1.z * texcol.y + red2bluePara2.x;
			texcol.z = red2bluePara2.y * texcol.z + red2bluePara2.y;

		}
		//blue texture to red
		else if (texcol.x < texcol.z) {
			texcol.x = blue2redPara1.x * texcol.z + blue2redPara1.y;
			texcol.y = blue2redPara1.z * texcol.y + blue2redPara2.x;
			texcol.z = blue2redPara2.y * texcol.z + blue2redPara2.z;

		}

		texcol.w *= indataCol.a;
		return texcol;
	}

	// received Unit Red & Scanned Red & Cmd Object Red 0.95 0 0
	else if ((indataCol.r - indataCol.g - indataCol.b ) == 0.95) {
		//blue texture to red
		if (texcol.x < (texcol.z - texVar)) {
			texcol.x = texcol.z;
			texcol.z = cmdblue2redPara.x * texcol.y + cmdblue2redPara.y;
			texcol.y = cmdblue2redPara.z * texcol.y + cmdblue2redPara.w;
			texcol.w *= indataCol.a;
			return texcol;
		}
		//red texture as original
		else if (texcol.x > (texcol.z + texVar)) {
			texcol.w *= indataCol.a;
			return texcol;
		}
		//other texture with cmd scanned red
		else {
			return texcol * indataCol;
		}
	}

	// received text blue color 0 0 0.99, and other color that shold be remain original
	else if (((indataCol.b - indataCol.g - indataCol.r) == 0.99)
		|| ((abs(indataCol.r - otherBlue1In.r) <= colVar) &&
		(abs(indataCol.g - otherBlue1In.g) <= colVar) &&
			(abs(indataCol.b - otherBlue1In.b) <= colVar)) 
		|| ((abs(indataCol.r - otherBlue2In.r) <= colVar) &&
		(abs(indataCol.g - otherBlue2In.g) <= colVar) &&
			(abs(indataCol.b - otherBlue2In.b) <= colVar))) {
		//turn out as original
		texcol.w *= indataCol.a;
		return texcol;
		//return texcol;
	}

	// received unit blue color 0 0 0.96
	else if ((indataCol.b - indataCol.g - indataCol.r) == 0.96) {
		// other texture with unit blue
		if (texcol.x >= texcol.z) {
			texcol.x *= unitBlueIn.x;
			texcol.y *= unitBlueIn.y;
			texcol.z *= unitBlueIn.z;
		}
		//blue texture as original
		texcol.w *= indataCol.a;
		return texcol;

	}

	// received unit/text green color 0 0.99 0
	else if ((indataCol.g - indataCol.b - indataCol.r) == 0.99) {
		// blue texture to green
		if (texcol.x <= texcol.z) {
			texcol.z = texcol.x;
			texcol.x = texcol.x * blue2greenPara.x + blue2greenPara.y;
			texcol.y = texcol.y * blue2greenPara.z + blue2greenPara.w;
		}
		//red texture to orange
		//red texture remain as red
		else{
		// * =0.25
			// texcol.z *= unitBlueIn.x;
		}
		texcol.w *= indataCol.a;
		return texcol;
	}

	// received text orange color 0.98 0 0
	else if ((indataCol.r - indataCol.g - indataCol.b ) == 0.98) {
		//red texture to grayscale text
		if ((texcol.x > texcol.z)) {
			texcol.x = texVar + (texcol.x + texcol.y + texcol.z) / divGrayscale;
			texcol.y = texcol.x;
			texcol.z = texcol.x;
		}
		//blue texture as original
		texcol.w *= indataCol.a;
		return texcol;
	}

	// received text gray color 0 0 0.98
	else if ((indataCol.b - indataCol.r - indataCol.g ) == 0.98) {
		//red texture to cyan
		if (texcol.x > texcol.z) {
			texcol.x = red2bluePara1.x * texcol.y + red2bluePara1.y;
			texcol.y = red2bluePara1.z * texcol.y + red2bluePara2.x;
			texcol.z = red2bluePara2.y * texcol.z + red2bluePara2.y;
			// *= 0.76
			texcol.z *= cmdOrangeIn.x;
		}
		//blue texture to red
		else if (texcol.x < texcol.z) {
			texcol.x = blue2redPara1.x * texcol.z + blue2redPara1.y;
			texcol.y = blue2redPara1.z * texcol.y + blue2redPara2.x;
			texcol.z = blue2redPara2.y * texcol.z + blue2redPara2.z;
		}

		texcol.w *= indataCol.a;
		return texcol;
	}

	// received text yellow color 0.97 0 0
	else if ((indataCol.r - indataCol.g - indataCol.b ) == 0.97) {
		//red texture to orange
		if ((texcol.x > texcol.z)) {
			// *= 0.25
			texcol.z *= unitBlueIn.x;
		}
		//blue texture to green
		else if (texcol.x <= texcol.z) {
			texcol.z = texcol.x;
			texcol.x = texcol.x * blue2greenPara.x + blue2greenPara.y;
			texcol.y = texcol.y * blue2greenPara.z + blue2greenPara.w;
		}		
		texcol.w *= indataCol.a;
		return texcol;
	}

	// received text tangerie color 0.96 0 0
	else if ((indataCol.r - indataCol.g - indataCol.b ) == 0.96) {
		//red texture to orange
		if ((texcol.x > texcol.z)) {
			// *= 0.25
			texcol.z *= unitBlueIn.x;
		}
		//blue texture to cyan
		else if (texcol.x < texcol.z) {
			// *= 0.76
			texcol.z *= cmdOrangeIn.x;
		}

		texcol.w *= indataCol.a;
		return texcol;
	}

	// received unit/line gray color  0.7 0.7 0.7
	else if ((indataCol.r == indataCol.g ) && (indataCol.g == indataCol.b) && (indataCol.r == textGrayIn.b)) {
		//red texture to green (line)
		if (texcol.x > texcol.z) {

			texcol.x = gray2greenPara.x * texcol.y + gray2greenPara.y;
			texcol.z = texcol.y + gray2greenPara.z;
			// + 0.71 here
			texcol.y = gray2greenPara.w * texcol.y + textBlueIn.y;

		}
		//blue texture to grayscale unit
		else if (texcol.x < texcol.z) {
			texcol.x =  (texcol.x + texcol.y + texcol.z) / divGrayscale;
			texcol.x -= textGrayIn.y;
			// texcol.x -= cmdOrangeIn.z;
			// texcol.x -= unitBlueIn.x;
			texcol.y = texcol.x;
			texcol.z = texcol.x;
		}

		//other texture as original
		texcol.w *= indataCol.a;
		return texcol;
	}

	// Cmd Icon/Line Yellow 
	else if ((abs(indataCol.r - cmdTangerieIn.r) <= colVar) &&
		(abs(indataCol.g - cmdTangerieIn.g) <= colVar) &&
			(abs(indataCol.b - cmdTangerieIn.b) <= colVar)) {
		
		//red texture to orange
		if (texcol.x > texcol.z) {
			texcol.x *= indataCol.r;
			texcol.y *= indataCol.g;
			texcol.z *= indataCol.b;
		}
		//other texture as original because yellow is too ugly
		texcol.w *= indataCol.a;
		return texcol;
	}

	// Cmd Icon/Line Purple 
	else if ((abs(indataCol.r - cmdPurpleIn.r) <= colVar) &&
		(abs(indataCol.g - cmdPurpleIn.g) <= colVar) &&
			(abs(indataCol.b - cmdPurpleIn.b) <= colVar)) {
		
		//red texture as blue
		if (texcol.x > texcol.z) {
			texcol.z = texcol.x ;
			texcol.x = purple2bluePara.x * texcol.y + purple2bluePara.y;
			texcol.y = purple2bluePara.z * texcol.y + purple2bluePara.w;
		}
		//other texture as original because purple is too ugly
		
		texcol.w *= indataCol.a;
		return texcol;
	}

	// other color
	else {
		return texcol * indataCol;
	}
}


float4 psQuadWTexOneTex(VS2PS indata) : COLOR
{
	float4 texcol = tex2D(sampler0Clamp, indata.Tex);

	// for dynamic indication 
	if ((indata.Col.r == indata.Col.g) && 
			// 0.99 or not
			// masked 
			(indata.Col.g == textRedIn.x)) {
			if (indata.Tex2.x > indiMask) {
				texcol.w = 0;
			}
			// blue to grayscale indi text
			else if ((texcol.x < texcol.z) && (indata.Col.b == textOrangeCol.x))  {
				// texcol.x = texVar + (texcol.x + texcol.y + texcol.z) / divGrayscale;
				texcol.x = (texcol.x + texcol.y + texcol.z) / divGrayscale;
				texcol.y = texcol.x;
				texcol.z = texcol.x;
			}

	// does not affect color of other instances
		texcol.w *= indata.Col.a;
		return texcol;

	}
	else {
		return transTexCol(indata.Col, texcol);

	}
}


float4 psQuadWTexOneTexMasked(VS2PS indata) : COLOR
{
	float4 texcol = tex2D(sampler0Clamp, indata.Tex);
	
	texcol.a *= tex2D(sampler1Clamp, indata.Tex2).a;
	
	return transTexCol(indata.Col, texcol);
}



technique Menu{pass{}}
technique Menu_States <bool Restore = true;> {
	pass BeginStates {
	}
	
	pass EndStates {
	}
}

technique QuadWithTexture
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		0, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0,
		0, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_COLOR, 0,
		0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 0,
		0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 1,
		DECLARATION_END	// End macro
	};
>
{
	pass notex
	{
		// App alpha/depth settings
		AlphaBlendEnable = (bAlphaBlend);
		SrcBlend = (dwSrcBlend);
		DestBlend = (dwDestBlend);
		AlphaTestEnable = (bAlphaTest);
		AlphaFunc = (dwAlphaFunc);
		AlphaRef = (dwAlphaRef);
		ZEnable = (dwZEnable);
		ZFunc = (dwZFunc);
		ZWriteEnable = (bZWriteEnable);
		
		VertexShader = compile vs_3_0 vsFFP();
		PixelShader = compile ps_3_0 psQuadWTexNoTex();
	}
	
	pass tex
	{
		// App alpha/depth settings
		AlphaBlendEnable = (bAlphaBlend);
		SrcBlend = (dwSrcBlend);
		DestBlend = (dwDestBlend);
		AlphaTestEnable = (bAlphaTest);
		AlphaFunc = (dwAlphaFunc);
		AlphaRef = (dwAlphaRef);
		ZEnable = (dwZEnable);
		ZFunc = (dwZFunc);
		ZWriteEnable = (bZWriteEnable);
		
		VertexShader = compile vs_3_0 vsFFPChat();
		PixelShader = compile ps_3_0 psQuadWTexOneTex();
	}
	
	pass masked
	{
		// App alpha/depth settings
		AlphaBlendEnable = (bAlphaBlend);
		SrcBlend = (dwSrcBlend);
		DestBlend = (dwDestBlend);
		AlphaTestEnable = (bAlphaTest);
		AlphaFunc = (dwAlphaFunc);
		AlphaRef = (dwAlphaRef);
		ZEnable = (dwZEnable);
		ZFunc = (dwZFunc);
		ZWriteEnable = (bZWriteEnable);
		
		VertexShader = compile vs_3_0 vsFFPMasked();
		PixelShader = compile ps_3_0 psQuadWTexOneTexMasked();
	}
}

technique QuadCache
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		0, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_POSITION, 0,
		0, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_COLOR, 0,
		0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 0,
		0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 1,
		DECLARATION_END	// End macro
	};
>
{
	pass p0
	{
		AlphaBlendEnable = FALSE;
		AlphaTestEnable = TRUE;
		AlphaFunc = GREATER;
		AlphaRef = 0;
		ZEnable = TRUE;
		ZFunc = LESS;
		ZWriteEnable = TRUE;
		TextureFactor = 0xFFFFFFFF;
		
		// App pixel settings
		ColorOp[0] = ADD;
		ColorArg1[0] = TEXTURE;
		ColorArg2[0] = TFACTOR;
		ColorOp[1] = MODULATE;
		ColorArg1[1] = CURRENT;
		ColorArg2[1] = DIFFUSE;
		ColorOp[2] = DISABLE;
		AlphaOp[0] = ADD;
		AlphaArg1[0] = TEXTURE;
		AlphaArg2[0] = TFACTOR;
		AlphaOp[1] = MODULATE;
		AlphaArg1[1] = CURRENT;
		AlphaArg2[1] = DIFFUSE;
		AlphaOp[2] = DISABLE;

		Texture[0] = (texture0);
		AddressU[0] = CLAMP;
		AddressV[0] = CLAMP;
		MipFilter[0] = LINEAR;
		MinFilter[0] = LINEAR;
		MagFilter[0] = LINEAR;

		VertexShader = compile vs_3_0 vsFFP();
		PixelShader = NULL;
	}
}
