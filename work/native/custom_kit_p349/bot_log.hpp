// Bounded, change-only Bot receive evidence beside the actual process EXE.
// Reuse resolved Win32 APIs and the serialized small diagnostic text buffer;
// no CRT, worker thread, object re-read, persisted ABI or gameplay decision.
static unsigned short BotLogPath[1024];
static U BotLogLastTick=0,BotLogLastKey=0,BotLogWrites=0,BotLogError=0;
static U BotLogReasons[16]={};
static bool BotLogAppendPath(U& length,const char* text){
 for(U i=0;text[i];++i){if(length+1>=1024){BotLogError=206;return false;}BotLogPath[length++]=(B)text[i];}BotLogPath[length]=0;return true;
}
static bool BotLogDirectoryOkay(){if(TravelerLogCreateDirectory(BotLogPath,0))return true;U error=TravelerLogReadError();if(error==183)return true;BotLogError=error;return false;}
static bool BotLogPreparePath(){
 U length=TravelerLogReadModulePath(0,BotLogPath,1024);if(!length||length>=1024){BotLogError=length>=1024?206:TravelerLogReadError();return false;}
 while(length&&BotLogPath[length-1]!='\\'&&BotLogPath[length-1]!='/')--length;if(!length){BotLogError=161;return false;}BotLogPath[length]=0;
 return BotLogAppendPath(length,"BF2OE")&&BotLogDirectoryOkay()&&BotLogAppendPath(length,"\\logs")&&BotLogDirectoryOkay()&&BotLogAppendPath(length,"\\BF2OE.Bot.txt");
}
static void WriteBotReceiveLog(const BotReceiveRecord& record,const BotReceiveDiagnostic& diagnostic){
 if(record.reason<16)++BotLogReasons[record.reason];
 if(TravelerLogBusy||!TravelerLogResolve())return;
 U key=2166136261u;U values[]={record.generation,record.mode,record.reason,record.caller,record.ai,diagnostic.policyReady,diagnostic.slotCounts[0],diagnostic.slotCounts[1],diagnostic.poolFailure[0],diagnostic.poolFailure[1],diagnostic.appliedMask};
 for(U i=0;i<sizeof(values)/sizeof(values[0]);++i)key=(key^values[i])*16777619u;
 U tick=TravelerLogReadTick();if(BotLogWrites&&(key==BotLogLastKey||(U)(tick-BotLogLastTick)<2000u))return;
 // Rate-limit attempts too, including a non-writable game folder. On a later
 // status change an unsuccessful write can be tried again after two seconds.
 if(BotLogError&&(U)(tick-BotLogLastTick)<2000u)return;BotLogLastTick=tick;
 TravelerLogScope scope;BotLogError=0;if(!BotLogPreparePath())return;
 TravelerLogLength=0;TravelerLogOverflow=false;TravelerLogLiteral("BF2OE.Bot/1\r\nphase=receive_return\r\n");
 TravelerLogValue("pid",TravelerLogReadPid());TravelerLogValue("tick",tick);TravelerLogValue("sequence",record.sequence);TravelerLogValue("generation",record.generation);
 TravelerLogValue("mode",record.mode);TravelerLogValue("reason",record.reason);TravelerLogValue("ai",record.ai);TravelerLogValue("team",record.team);TravelerLogValue("class",record.position);
 TravelerLogValue("caller",record.caller,true);TravelerLogValue("firstPlayer",record.first,true);TravelerLogValue("boundPlayer",diagnostic.boundPlayer,true);TravelerLogValue("chosenPlayer",record.player,true);
 TravelerLogValue("oldKit",record.oldKit,true);TravelerLogValue("prepared",record.prepared);TravelerLogValue("selectedSlots",record.result);TravelerLogValue("nativeReceiveResult",diagnostic.receiveResult);TravelerLogValue("inventoryObserved",diagnostic.observed);TravelerLogValue("appliedSlotsMask",diagnostic.appliedMask);
 TravelerLogValue("staticPolicyReady",diagnostic.policyReady);TravelerLogValue("staticTicket",diagnostic.staticTicket);TravelerLogValue("progressionTicket",diagnostic.progressionTicket);TravelerLogValue("progressionMode",diagnostic.progressionMode);
 TravelerLogValue("slot2Pool",diagnostic.slotCounts[0]);TravelerLogValue("slot3Pool",diagnostic.slotCounts[1]);TravelerLogValue("slot2PoolFailure",diagnostic.poolFailure[0]);TravelerLogValue("slot3PoolFailure",diagnostic.poolFailure[1]);
 TravelerLogLiteral("slot2Name=");TravelerLogName(diagnostic.names[0]);TravelerLogLiteral("\r\nslot3Name=");TravelerLogName(diagnostic.names[1]);TravelerLogLiteral("\r\n");
 TravelerLogValue("totalReceives",CustomKitP349BotTrace.count);TravelerLogValue("totalPrepared",CustomKitP349BotTrace.prepared);TravelerLogValue("totalDenied",CustomKitP349BotTrace.denied);
 TravelerLogLiteral("reasonCounts=");for(U i=0;i<16;++i){if(i)TravelerLogCharacter(',');TravelerLogUnsigned(i);TravelerLogCharacter(':');TravelerLogUnsigned(BotLogReasons[i]);}TravelerLogLiteral("\r\n");
 if(TravelerLogOverflow){BotLogError=122;return;}
 void* file=TravelerLogCreateFile(BotLogPath,0x40000000u,1,0,2,0x80,0);if(file==(void*)0xffffffffu){BotLogError=TravelerLogReadError();return;}
 U written=0;bool okay=TravelerLogWriteBytes(file,TravelerLogText,TravelerLogLength,&written,0)!=0&&written==TravelerLogLength;
 if(!okay){BotLogError=TravelerLogReadError();if(!BotLogError)BotLogError=29;}
 if(!TravelerLogCloseFile(file)){if(okay)BotLogError=TravelerLogReadError();okay=false;}
 if(okay){++BotLogWrites;BotLogLastKey=key;}
}
