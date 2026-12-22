/*  The VST 2.4 binary interface, written out from its published layout for this project.

    Steinberg no longer hands out the VST2 SDK, and this is not a copy of it: only the numbers, names and structure
    layouts that a host such as Ableton Live 9 and JUCE's VST2 wrapper need in order to talk to each other.

    JUCE includes this file inside a namespace, so it must not include anything itself.
*/
#ifndef TERRAWIRE_VST2_AEFFECT_H
#define TERRAWIRE_VST2_AEFFECT_H

#if defined (_WIN32)
 #define VSTCALLBACK __cdecl
#else
 #define VSTCALLBACK
#endif

typedef short VstInt16;
typedef int VstInt32;
typedef long long VstInt64;
#if defined (_WIN64) || defined (__LP64__)
typedef VstInt64 VstIntPtr;
#else
typedef VstInt32 VstIntPtr;
#endif

struct AEffect;

typedef VstIntPtr (VSTCALLBACK* audioMasterCallback) (AEffect*, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt);
typedef VstIntPtr (VSTCALLBACK* AEffectDispatcherProc) (AEffect*, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt);
typedef void (VSTCALLBACK* AEffectProcessProc) (AEffect*, float** inputs, float** outputs, VstInt32 frames);
typedef void (VSTCALLBACK* AEffectProcessDoubleProc) (AEffect*, double** inputs, double** outputs, VstInt32 frames);
typedef void (VSTCALLBACK* AEffectSetParameterProc) (AEffect*, VstInt32 index, float value);
typedef float (VSTCALLBACK* AEffectGetParameterProc) (AEffect*, VstInt32 index);

/** What a plugin hands to its host. */
struct AEffect
{
    VstInt32 magic;                                  // 'VstP'
    AEffectDispatcherProc dispatcher;
    AEffectProcessProc process;                      // superseded by processReplacing
    AEffectSetParameterProc setParameter;
    AEffectGetParameterProc getParameter;
    VstInt32 numPrograms, numParams, numInputs, numOutputs;
    VstInt32 flags;
    VstIntPtr resvd1, resvd2;                        // belong to the host
    VstInt32 initialDelay;                           // latency in samples
    VstInt32 realQualities, offQualities;            // no longer used
    float ioRatio;                                   // no longer used
    void* object;                                    // belongs to the plugin
    void* user;
    VstInt32 uniqueID, version;
    AEffectProcessProc processReplacing;
    AEffectProcessDoubleProc processDoubleReplacing;
    char future[56];
};

static_assert (sizeof (void*) != 8 || sizeof (AEffect) == 192, "The host reads this structure byte by byte");

enum VstAEffectFlags
{
    effFlagsHasEditor = 1 << 0,
    effFlagsCanReplacing = 1 << 4,
    effFlagsProgramChunks = 1 << 5,
    effFlagsIsSynth = 1 << 8,
    effFlagsNoSoundInStop = 1 << 9,
    effFlagsCanDoubleReplacing = 1 << 12
};

struct ERect { VstInt16 top, left, bottom, right; };

/** Requests from the host to the plugin. */
enum AEffectOpcodes
{
    effOpen = 0, effClose, effSetProgram, effGetProgram, effSetProgramName, effGetProgramName, effGetParamLabel,
    effGetParamDisplay, effGetParamName,
    effSetSampleRate = 10, effSetBlockSize, effMainsChanged, effEditGetRect, effEditOpen, effEditClose,
    effEditIdle = 19,
    effIdentify = 22, effGetChunk, effSetChunk, effProcessEvents, effCanBeAutomated, effString2Parameter,
    effGetProgramNameIndexed = 29,
    effConnectInput = 31, effConnectOutput, effGetInputProperties, effGetOutputProperties, effGetPlugCategory,
    effOfflineNotify = 38, effOfflinePrepare, effOfflineRun, effProcessVarIo, effSetSpeakerArrangement,
    effSetBypass = 44, effGetEffectName,
    effGetVendorString = 47, effGetProductString, effGetVendorVersion, effVendorSpecific, effCanDo, effGetTailSize, effIdle,
    effGetParameterProperties = 56, effKeysRequired, effGetVstVersion, effEditKeyDown, effEditKeyUp, effSetEditKnobMode,
    effGetMidiProgramName, effGetCurrentMidiProgram, effGetMidiProgramCategory, effHasMidiProgramsChanged,
    effGetMidiKeyName, effBeginSetProgram, effEndSetProgram, effGetSpeakerArrangement, effShellGetNextPlugin,
    effStartProcess, effStopProcess, effSetTotalSampleToProcess, effSetPanLaw, effBeginLoadBank, effBeginLoadProgram,
    effSetProcessPrecision, effGetNumMidiInputChannels, effGetNumMidiOutputChannels
};

/** Requests from the plugin to the host. */
enum AudioMasterOpcodesX
{
    audioMasterAutomate = 0, audioMasterVersion, audioMasterCurrentId, audioMasterIdle, audioMasterPinConnected,
    audioMasterWantMidi = 6, audioMasterGetTime, audioMasterProcessEvents, audioMasterSetTime, audioMasterTempoAt,
    audioMasterGetNumAutomatableParameters, audioMasterGetParameterQuantization, audioMasterIOChanged,
    audioMasterNeedIdle, audioMasterSizeWindow, audioMasterGetSampleRate, audioMasterGetBlockSize,
    audioMasterGetInputLatency, audioMasterGetOutputLatency, audioMasterGetPreviousPlug, audioMasterGetNextPlug,
    audioMasterWillReplaceOrAccumulate, audioMasterGetCurrentProcessLevel, audioMasterGetAutomationState,
    audioMasterOfflineStart, audioMasterOfflineRead, audioMasterOfflineWrite, audioMasterOfflineGetCurrentPass,
    audioMasterOfflineGetCurrentMetaPass, audioMasterSetOutputSampleRate, audioMasterGetOutputSpeakerArrangement,
    audioMasterGetVendorString, audioMasterGetProductString, audioMasterGetVendorVersion, audioMasterVendorSpecific,
    audioMasterSetIcon, audioMasterCanDo, audioMasterGetLanguage, audioMasterOpenWindow, audioMasterCloseWindow,
    audioMasterGetDirectory, audioMasterUpdateDisplay, audioMasterBeginEdit, audioMasterEndEdit,
    audioMasterOpenFileSelector, audioMasterCloseFileSelector
};

enum VstStringConstants
{
    kVstMaxProgNameLen = 24, kVstMaxParamStrLen = 8, kVstMaxVendorStrLen = 64, kVstMaxProductStrLen = 64,
    kVstMaxEffectNameLen = 32, kVstMaxNameLen = 64, kVstMaxLabelLen = 64, kVstMaxShortLabelLen = 8,
    kVstMaxCategLabelLen = 24, kVstMaxFileNameLen = 100
};

enum VstPlugCategory
{
    kPlugCategUnknown = 0, kPlugCategEffect, kPlugCategSynth, kPlugCategAnalysis, kPlugCategMastering,
    kPlugCategSpacializer, kPlugCategRoomFx, kPlugSurroundFx, kPlugCategRestoration, kPlugCategOfflineProcess,
    kPlugCategShell, kPlugCategGenerator, kPlugCategMaxCount
};

#define kVstVersion 2400                             /* a macro, because JUCE uses it from outside its namespace */
enum VstProcessPrecision { kVstProcessPrecision32 = 0, kVstProcessPrecision64 };

//  The song position, filled in by the host --------------------------------------------------------------------------
struct VstTimeInfo
{
    double samplePos, sampleRate, nanoSeconds, ppqPos, tempo, barStartPos, cycleStartPos, cycleEndPos;
    VstInt32 timeSigNumerator, timeSigDenominator, smpteOffset, smpteFrameRate, samplesToNextClock, flags;
};

static_assert (sizeof (VstTimeInfo) == 88, "The host writes this structure byte by byte");

enum VstTimeInfoFlags
{
    kVstTransportChanged = 1, kVstTransportPlaying = 1 << 1, kVstTransportCycleActive = 1 << 2,
    kVstTransportRecording = 1 << 3, kVstAutomationWriting = 1 << 6, kVstAutomationReading = 1 << 7,
    kVstNanosValid = 1 << 8, kVstPpqPosValid = 1 << 9, kVstTempoValid = 1 << 10, kVstBarsValid = 1 << 11,
    kVstCyclePosValid = 1 << 12, kVstTimeSigValid = 1 << 13, kVstSmpteValid = 1 << 14, kVstClockValid = 1 << 15
};

enum VstSmpteFrameRate
{
    kVstSmpte24fps = 0, kVstSmpte25fps, kVstSmpte2997fps, kVstSmpte30fps, kVstSmpte2997dfps, kVstSmpte30dfps,
    kVstSmpteFilm16mm, kVstSmpteFilm35mm, kVstSmpte239fps = 10, kVstSmpte249fps, kVstSmpte599fps, kVstSmpte60fps
};

//  MIDI, which this plugin does not use but the wrapper mentions -----------------------------------------------------
enum VstEventTypes { kVstMidiType = 1, kVstSysExType = 6 };

struct VstEvent { VstInt32 type, byteSize, deltaFrames, flags; char data[16]; };
struct VstEvents { VstInt32 numEvents; VstIntPtr reserved; VstEvent* events[2]; };

struct VstMidiEvent
{
    VstInt32 type, byteSize, deltaFrames, flags, noteLength, noteOffset;
    char midiData[4], detune, noteOffVelocity, reserved1, reserved2;
};

struct VstMidiSysexEvent
{
    VstInt32 type, byteSize, deltaFrames, flags, dumpBytes;
    VstIntPtr resvd1;
    char* sysexDump;
    VstIntPtr resvd2;
};

struct MidiKeyName
{
    VstInt32 thisProgramIndex, thisKeyNumber;
    char keyName[kVstMaxNameLen];
    VstInt32 reserved, flags;
};

//  Channels ----------------------------------------------------------------------------------------------------------
enum VstPinPropertiesFlags { kVstPinIsActive = 1, kVstPinIsStereo = 2, kVstPinUseSpeaker = 4 };

struct VstPinProperties
{
    char label[kVstMaxLabelLen];
    VstInt32 flags, arrangementType;
    char shortLabel[kVstMaxShortLabelLen];
    char future[48];
};

struct VstSpeakerProperties
{
    float azimuth, elevation, radius, reserved;
    char name[kVstMaxNameLen];
    VstInt32 type;
    char future[28];
};

struct VstSpeakerArrangement
{
    VstInt32 type, numChannels;
    VstSpeakerProperties speakers[8];
};

enum VstSpeakerType
{
    kSpeakerUndefined = 0x7fffffff,
    kSpeakerM = 0, kSpeakerL, kSpeakerR, kSpeakerC, kSpeakerLfe, kSpeakerLs, kSpeakerRs, kSpeakerLc, kSpeakerRc,
    kSpeakerS, kSpeakerSl, kSpeakerSr, kSpeakerTm, kSpeakerTfl, kSpeakerTfc, kSpeakerTfr, kSpeakerTrl, kSpeakerTrc,
    kSpeakerTrr, kSpeakerLfe2
};

enum VstSpeakerArrangementType
{
    kSpeakerArrUserDefined = -2, kSpeakerArrEmpty = -1,
    kSpeakerArrMono = 0, kSpeakerArrStereo, kSpeakerArrStereoSurround, kSpeakerArrStereoCenter, kSpeakerArrStereoSide,
    kSpeakerArrStereoCLfe, kSpeakerArr30Cine, kSpeakerArr30Music, kSpeakerArr31Cine, kSpeakerArr31Music,
    kSpeakerArr40Cine, kSpeakerArr40Music, kSpeakerArr41Cine, kSpeakerArr41Music, kSpeakerArr50, kSpeakerArr51,
    kSpeakerArr60Cine, kSpeakerArr60Music, kSpeakerArr61Cine, kSpeakerArr61Music, kSpeakerArr70Cine, kSpeakerArr70Music,
    kSpeakerArr71Cine, kSpeakerArr71Music, kSpeakerArr80Cine, kSpeakerArr80Music, kSpeakerArr81Cine, kSpeakerArr81Music,
    kSpeakerArr102
};

#endif
