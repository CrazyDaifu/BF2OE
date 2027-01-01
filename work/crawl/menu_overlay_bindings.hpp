#pragma once
// Reviewed F-00 menu overlay identity. The package is built deterministically by
// work/crawl/build_menu_overlay.py from the stock-1.5-based F-00 mainMenu.swf and
// committed as work/bf2-native/Assets/BF2OEMenu.zip. The host embeds the same
// asset (BF2OEMenu.zip/MenuPackInfo) and deploys it as BF2OE/resources/BF2OEMenu.zip.
// Package SHA-256: 5736b485f181a23d1a0e6325aca6cd65f3a6c2e57e9afd0130e3a6f02e37fe37
// SWF MD5:        80637fdbe273953edda63fd9a3d74694
// SWF SHA-256:    98bd2c263a70b1645d70c90f844f4470f1e5bf5c1a802ab9fe7f7ab8a06d4c76
static const unsigned int MenuOverlayPackBytes=2065901u;
static const unsigned int MenuOverlayPackFNV=4153874943u;
static const unsigned int MenuOverlaySwfBytes=2065741u;
static const unsigned int MenuOverlaySwfFNV=4189108119u;
static const char MenuOverlayPackPath[]="BF2OE\\resources\\BF2OEMenu.zip";
static const char MenuOverlaySwfPath[]="Menu/External/FlashMenu/mainMenu.swf";
