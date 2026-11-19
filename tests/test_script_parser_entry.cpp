// test_script_parser_entry.cpp -- production _RES.TXT line-reader contracts
//
// ReadWeaponLine()/ReadCharacterLine() dispatch free-form text fields
// (name/file/gunshot/pic1/picc/bModel) before the numeric/flag dispatch and
// before the block openers. A modded name or path can contain a field key or
// a block name as a substring; these tests drive the real readers with such
// values so a text line can neither be strict-parsed as a number nor open a
// block that consumes the rest of the stream.

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "Hunt.h"
#include "Game/CharacterInternal.h"
#include "Core/PlayerSettings.h"
#include "Core/PlayerSprint.h"
#include "Core/SpawnRegion.h"
#include "Loaders/LoadDiagnostics.h"
#include "test_support.h"

// Production entry points defined in Hunt/Loaders/ScriptParser.cpp.
void ReadWeaponLine(FILE* stream, char* _value, char line[256]);
void ReadCharacterLine(FILE* stream, char* _value, char line[256],
                       bool& spawnInfoOverwrite, bool& spawnGroupOverwrite,
                       bool& idleOverwrite, bool& idle2Overwrite,
                       bool& roarOverwrite, bool& killOverwrite,
                       bool& waterDieOverwrite, bool& deathTypeOverwrite,
                       bool& trophyTypeOverwrite, bool& idleGroupOverwrite,
                       bool& idle2GroupOverwrite, bool& memberOverwrite);

// Section/common entry points exercised by the split characterization tests.
void ReadWeapons(FILE* stream);
void ReadCharacters(FILE* stream);
void readBool(char* value, BOOL& out);
void readBool(char* value, bool& out);
void SkipSector(FILE* stream);

// Dedup slice: the shared overwrite filter, the paired readers that are
// folded into shared helpers, and one wipe helper that exercises the shared
// slot-wipe template.
bool OverwriteBlockApplies(const char* line, const char* projectName,
                           int timeOfDay, int dinSelect);
void ReadAvoid(FILE* stream);
void ReadRegion(FILE* stream);
void ReadSpawnInfo(FILE* stream);
void ReadSpawnInfoPack(FILE* stream);
void ReadIdleGroupInfo(FILE* stream);
void ReadIdle2GroupInfo(FILE* stream);
void WipeKillTypes();

namespace {

// Keeps a line and its post-'=' value pointer in stable mutable storage; the
// production signatures take char* even though they only read the text.
class ScriptLine final
{
public:
    explicit ScriptLine(const char* text)
        : m_text(text, text + std::strlen(text) + 1)
    {}

    char* data() { return m_text.data(); }

    char* value()
    {
        char* equals = std::strchr(m_text.data(), '=');
        return equals ? equals + 1 : m_text.data();
    }

private:
    std::vector<char> m_text;
};

using test_support::TempScript;

void CallWeaponLine(FILE* stream, const char* text)
{
    ScriptLine line(text);
    ReadWeaponLine(stream, line.value(), line.data());
}

void CallCharacterLine(FILE* stream, const char* text)
{
    ScriptLine line(text);
    bool spawnInfoFlag = false, spawnGroupFlag = false, idleFlag = false,
         idle2Flag = false, roarFlag = false, killFlag = false,
         waterDieFlag = false, deathTypeFlag = false, trophyTypeFlag = false,
         idleGroupFlag = false, idle2GroupFlag = false, memberFlag = false;
    ReadCharacterLine(stream, line.value(), line.data(),
                      spawnInfoFlag, spawnGroupFlag, idleFlag, idle2Flag,
                      roarFlag, killFlag, waterDieFlag, deathTypeFlag,
                      trophyTypeFlag, idleGroupFlag, idle2GroupFlag, memberFlag);
}

void ResetWeapon()
{
    TotalW = 0;
    WeapInfo[0] = TWeapInfo{};
}

void ResetCharacter()
{
    g_CharacterRoster.Reset();
    g_CharacterRoster.BeginDefinition(0);
    TotalC = 0;
    DinoInfo[0] = TDinoInfo{};
}

TEST(RosterIntegration, InstalledResourceScript)
{
    if (!std::getenv("C2_ROSTER_PROBE"))
        GTEST_SKIP() << "Opt-in: run from a backed-up deployed game directory";
    EXPECT_NO_THROW(LoadResourcesScript());
    EXPECT_GT(TotalC, 128);
    EXPECT_EQ(TotalC, DinoInfo.size());
    EXPECT_EQ(TotalC, ChInfo.size());
    EXPECT_TRUE(g_CharacterRoster.Frozen());
    std::cout << "Loaded and finalized " << TotalC << " character definitions\n";
}

TEST(RosterIntegration, InstalledStockSessionMatrix)
{
    if (!std::getenv("C2_STOCK_SESSION_AUDIT"))
        GTEST_SKIP() << "Opt-in read-only script audit; run from the stock game directory";

    int baselineCount = -1;
    int checked = 0;
    auto audit = [&](const char* project, int time, GameMode mode, bool observer, int weapons) {
        SCOPED_TRACE(project);
        SCOPED_TRACE(time);
        SCOPED_TRACE(static_cast<int>(mode));
        g_CharacterRoster.Reset();
        strcpy_s(ProjectName, project);
        g_GameMode = mode;
        ObservMode = observer;
        OptDayNight = time;
        WeaponPres = weapons;
        LoadDiagnostics::Instance().Clear();
        LoadDiagnostics::Instance().SetMode(LoadMode::Lenient);

        ASSERT_NO_THROW(LoadResourcesScript());
        ASSERT_GT(TotalC, 0);
        ASSERT_GT(TotalW, 0);
        if (baselineCount < 0) baselineCount = TotalC;
        EXPECT_EQ(TotalC, baselineCount);
        EXPECT_EQ(DinoInfo.size(), TotalC);
        EXPECT_EQ(ChInfo.size(), TotalC);
        EXPECT_TRUE(g_CharacterRoster.Frozen());
        if (mode != GameMode::SurvivalMode)
            EXPECT_EQ(WeaponPres, weapons); // Includes the valid trophy/observer zero mask.
        else
            EXPECT_GT(WeaponPres, 0); // Stock common block supplies the Survival weapon.

        for (int c = 0; c < TotalC; ++c) {
            EXPECT_GE(DinoInfo[c].Clone, 0);
            EXPECT_LT(DinoInfo[c].Clone, AI_FAMILY_CAPACITY);
        }
        if (std::strcmp(project, "huntdat/areas/area7") == 0 && mode == GameMode::Normal) {
            bool foundTrapRegion = false;
            for (int c = 0; c < TotalC; ++c) {
                if (std::strcmp(DinoInfo[c].Name, "Poacher Trap") != 0) continue;
                for (int s = 0; s < DinoInfo[c].SpawnInfoCh; ++s) {
                    const int group = DinoInfo[c].SpawnInfo[s].spawnGroup;
                    ASSERT_GE(group, 0);
                    ASSERT_LT(group, TotalSpawnGroup);
                    for (int regionIndex = 0; regionIndex < spawnGroup[group].spawnRegionCh; ++regionIndex) {
                        const auto& region = spawnGroup[group].spawnRegion[regionIndex];
                        if (region.YMin == 602 && region.YMax == 487) {
                            foundTrapRegion = true;
                            EXPECT_EQ(SpawnRegionRandomMaximum(region.YMin, region.YMax), -115);
                        }
                    }
                }
            }
            EXPECT_TRUE(foundTrapRegion); // Confirm this is effective production data, not dead text.
        }
        std::cout << "Session script: " << project << " time=" << time
                  << " mode=" << static_cast<int>(mode) << " observer=" << observer
                  << " definitions=" << TotalC << " weapons=" << TotalW
                  << " mask=" << WeaponPres
                  << " diagnostics=" << LoadDiagnostics::Instance().Count() << '\n';
        ++checked;
    };

    for (int area = 1; area <= 8; ++area) {
        char project[128];
        sprintf_s(project, "huntdat/areas/area%d", area);
        for (int time = 0; time <= 2; ++time)
            audit(project, time, GameMode::Normal, false, 1);
    }
    audit("huntdat/areas/trophy", 1, GameMode::TrophyMode, false, 0);
    for (int time = 0; time <= 2; ++time) {
        audit("huntdat/areas/area1", time, GameMode::Normal, true, 0);
        audit("huntdat/areas/area8", time, GameMode::SurvivalMode, false, 0);
    }
    EXPECT_EQ(checked, 31);
    g_CharacterRoster.Reset();
    g_GameMode = GameMode::Normal;
    ObservMode = false;
    ProjectName[0] = 0;
    LoadDiagnostics::Instance().Clear();
}

void ResetSpawnGroup()
{
    TotalSpawnGroup = 0;
    spawnGroup[0] = TSpawnGroup{};
}

void ResetPackType()
{
    packTypeCount = 0;
    packType[0] = TPackType{};
}

}  // namespace

void PrintLog(LPSTR)
{
}

void PrintLogVerbose(LPSTR message)
{
    PrintLog(message);
}

LPVOID _HeapAlloc(HANDLE, DWORD, DWORD)
{
    return nullptr;
}

LPVOID _HeapAlloc(HANDLE, DWORD, DWORD, MemoryTag)
{
    return nullptr;
}

LPVOID _HeapAllocImpl(HANDLE, DWORD, DWORD, MemoryTag, const char*, int)
{
    return nullptr;
}

BOOL _HeapFree(HANDLE, DWORD, LPVOID)
{
    return TRUE;
}

[[noreturn]] void DoHalt(LPSTR message)
{
    throw std::runtime_error(message ? message : "halt");
}

TEST(ScriptParserEntry, WeaponTextValuesReachOnlyTextFields)
{
    ResetWeapon();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    // Every value below contains a numeric/flag key as a lowercase substring
    // ('crossbow' -> cross, 'separated' -> rate, 'reload_click' -> reload).
    // None of them may consume the text as a number.
    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "name = 'crossbow'"));
    EXPECT_STREQ(WeapInfo[0].Name, "crossbow");
    EXPECT_FALSE(WeapInfo[0].cross);
    EXPECT_EQ(WeapInfo[0].crossRed, 0);

    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "file = 'models/separated/rifle.car'"));
    EXPECT_STREQ(WeapInfo[0].FName, "models/separated/rifle.car");
    EXPECT_FLOAT_EQ(WeapInfo[0].Rate, 0.0f);

    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "gunshot = 'sounds/reload_click.wav'"));
    EXPECT_STREQ(WeapInfo[0].SFXName, "sounds/reload_click.wav");
    EXPECT_TRUE(WeapInfo[0].MGSSound);
    EXPECT_EQ(WeapInfo[0].Reload, 0);

    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "bModel = 'proj/rate_thing.car'"));
    EXPECT_STREQ(WeapInfo[0].BLName, "proj/rate_thing.car");
    EXPECT_TRUE(WeapInfo[0].bullet);
    EXPECT_FLOAT_EQ(WeapInfo[0].Rate, 0.0f);

    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "pic1 = 'ammo/bullet1.tga'"));
    EXPECT_STREQ(WeapInfo[0].BFName, "ammo/bullet1.tga");

    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "picc = 'ammo/chamb1.tga'"));
    EXPECT_STREQ(WeapInfo[0].CFName, "ammo/chamb1.tga");
    EXPECT_TRUE(WeapInfo[0].picch);
}

TEST(ScriptParserEntry, WeaponNumericDispatchIsUnchanged)
{
    ResetWeapon();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "rate = 0.45"));
    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "land_power = 5"));
    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "reload = 3"));
    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "cross = TRUE"));
    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "recoil = 0.35"));

    EXPECT_FLOAT_EQ(WeapInfo[0].Rate, 0.45f);
    EXPECT_FLOAT_EQ(WeapInfo[0].Power, 5.0f);
    EXPECT_EQ(WeapInfo[0].Reload, 3);
    EXPECT_TRUE(WeapInfo[0].cross);
    EXPECT_FLOAT_EQ(WeapInfo[0].recoil, 0.35f);
}

TEST(ScriptParserEntry, CharacterTextValuesReachOnlyTextFields)
{
    ResetCharacter();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    // 'massive' contains the mass key; the name below contains it too.
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "file = 'models/massive/trex.car'"));
    EXPECT_STREQ(DinoInfo[0].FName, "models/massive/trex.car");
    EXPECT_FLOAT_EQ(DinoInfo[0].Mass, 0.0f);

    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "name = 'the mass'"));
    EXPECT_STREQ(DinoInfo[0].Name, "the mass");
    EXPECT_FLOAT_EQ(DinoInfo[0].Mass, 0.0f);
}

TEST(ScriptParserEntry, CharacterTextValuesDoNotOpenBlocks)
{
    ResetCharacter();
    // A block opener in a file path used to consume everything up to the next
    // '}'. The stream contains one such body per opener so the old behavior
    // would have advanced the corresponding count.
    TempScript stream(
        "spawnratio = 1\n"
        "}\n"
        "hunterAnim = 3\n"
        "}\n"
        "startChance = 0.5\n"
        "}\n"
        "sentinel = 7\n");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "file = 'models/spawninfo/trex.car'"));
    EXPECT_STREQ(DinoInfo[0].FName, "models/spawninfo/trex.car");
    EXPECT_EQ(DinoInfo[0].SpawnInfoCh, 0);

    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "file = 'models/killtype/trex.car'"));
    EXPECT_EQ(DinoInfo[0].killTypeCount, 0);

    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "file = 'models/idlegroup/trex.car'"));
    EXPECT_EQ(DinoInfo[0].idleGroupCount, 0);

    char line[256];
    ASSERT_NE(fgets(line, sizeof(line), stream.stream), nullptr);
    // The stream must still be at its first line: no text line may consume a
    // block body before the outer loop resumes.
    EXPECT_STREQ(line, "spawnratio = 1\n");
}

TEST(ScriptParserEntry, CharacterNumericDispatchIsUnchanged)
{
    ResetCharacter();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "health = 13.5"));
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "ai = 10"));
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "mass = 120.5"));
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "smellK = 0.8"));

    EXPECT_EQ(DinoInfo[0].Health0, 13);  // legacy truncation of 13.5
    EXPECT_EQ(DinoInfo[0].Clone, 10);
    EXPECT_FLOAT_EQ(DinoInfo[0].Mass, 120.5f);
    EXPECT_FLOAT_EQ(DinoInfo[0].SmellK, 0.8f);
}

namespace {

// Policy tests: the same legacy corpus that must keep loading in lenient mode
// (the player default) must be rejected by strict mode (CI / mod authoring).
class ScriptPolicyTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        LoadDiagnostics::Instance().Clear();
        LoadDiagnostics::Instance().SetMode(LoadMode::Lenient);
    }

    void TearDown() override
    {
        LoadDiagnostics::Instance().Clear();
        LoadDiagnostics::Instance().SetMode(LoadMode::Lenient);
    }
};

}  // namespace

TEST(BrachiosaurusRangeContractTest, ProductionRangeUsesDangerousSlotsWithoutCloneDefaults)
{
    const TDinoInfo savedDino = DinoInfo[0];
    const int savedOverride = DinoAggressMulti[0];
    const int savedOption = OptAgres;
    OptAgres = 128;
    DinoInfo[0] = {};
    TCharacter character = {};
    character.CType = 0;

    for (int clone : {AI_BRACHDANGER, AI_LANDBRACH}) {
        const TAIInfo savedBehavior = AIInfo[clone];
        AIInfo[clone] = {};
        character.Clone = clone;
        DinoInfo[0].aggress = clone == AI_LANDBRACH ? 64 : 85;
        const float expected = clone == AI_LANDBRACH ? 8208.0f : 10896.0f;
        for (int overrideValue : {0, 7}) {
            DinoAggressMulti[0] = overrideValue;
            EXPECT_FLOAT_EQ(GetCharacterAggressionRange(&character), expected);
            const float eventRange = GetCharacterHunterEventRange(&character);
            EXPECT_FLOAT_EQ(eventRange, expected * kHunterEventRangeScale);
            EXPECT_FALSE(ShouldFleeFromHunterEvent(DinoInfo[0].aggress, false,
                                                   5000.0f, eventRange));
        }
        AIInfo[clone] = savedBehavior;
    }

    DinoInfo[0] = savedDino;
    DinoAggressMulti[0] = savedOverride;
    OptAgres = savedOption;
}

TEST_F(ScriptPolicyTest, LegacyScalarCorpusLoadsWithoutDiagnostics)
{
    ResetCharacter();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "health = 13.5"));
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "scale0 = 1000.0"));
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "mass = 120.5"));
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "smellK = 0.8"));
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "ai = 10"));

    EXPECT_EQ(DinoInfo[0].Health0, 13);
    EXPECT_EQ(DinoInfo[0].Scale0, 1000);
    EXPECT_FLOAT_EQ(DinoInfo[0].Mass, 120.5f);
    EXPECT_FLOAT_EQ(DinoInfo[0].SmellK, 0.8f);
    EXPECT_EQ(DinoInfo[0].Clone, 10);
    EXPECT_EQ(LoadDiagnostics::Instance().Count(), 0u);
}

TEST_F(ScriptPolicyTest, MalformedScalarsRecoverWithDiagnostics)
{
    ResetCharacter();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "health = oops"));
    EXPECT_EQ(DinoInfo[0].Health0, 0);
    EXPECT_GE(LoadDiagnostics::Instance().Count(), 1u);

    const std::size_t afterFirst = LoadDiagnostics::Instance().Count();
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "mass = nan"));
    EXPECT_FLOAT_EQ(DinoInfo[0].Mass, 0.0f);
    EXPECT_GT(LoadDiagnostics::Instance().Count(), afterFirst);

    EXPECT_NO_THROW(CallCharacterLine(
        stream.stream, "ai = 99999999999999999999"));
    EXPECT_EQ(DinoInfo[0].Clone, (std::numeric_limits<int>::max)());
}

TEST_F(ScriptPolicyTest, OverlongTextFieldTruncatesWithDiagnostic)
{
    ResetWeapon();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    const std::string longPath(120, 'a');
    const std::string line = "file = '" + longPath + "'";

    EXPECT_NO_THROW(CallWeaponLine(stream.stream, line.c_str()));
    EXPECT_EQ(std::strlen(WeapInfo[0].FName), sizeof(WeapInfo[0].FName) - 1);
    EXPECT_GE(LoadDiagnostics::Instance().Count(), 1u);
}

TEST_F(ScriptPolicyTest, MissingQuotedValueClearsFieldWithDiagnostic)
{
    ResetWeapon();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(CallWeaponLine(stream.stream, "name = unquoted"));
    EXPECT_STREQ(WeapInfo[0].Name, "");
    EXPECT_GE(LoadDiagnostics::Instance().Count(), 1u);
}

TEST_F(ScriptPolicyTest, OutOfRangeIndexClampsWithDiagnostic)
{
    ResetCharacter();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "fearCall = 999"));
    EXPECT_TRUE(DinoInfo[0].fearCall[63]);
    EXPECT_GE(LoadDiagnostics::Instance().Count(), 1u);
}

TEST_F(ScriptPolicyTest, StrictModeHaltsOnRecoverableValues)
{
    LoadDiagnostics::Instance().SetMode(LoadMode::Strict);
    ResetCharacter();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_THROW(CallCharacterLine(stream.stream, "health = oops"),
                 std::runtime_error);
    EXPECT_THROW(CallCharacterLine(stream.stream, "mass = nan"),
                 std::runtime_error);
    EXPECT_THROW(CallCharacterLine(
                     stream.stream, "ai = 99999999999999999999"),
                 std::runtime_error);
    EXPECT_THROW(CallCharacterLine(stream.stream, "fearCall = 999"),
                 std::runtime_error);

    ResetWeapon();
    EXPECT_THROW(CallWeaponLine(stream.stream, "file = unquoted"),
                 std::runtime_error);
}

TEST_F(ScriptPolicyTest, StrictModeStillAcceptsLegacyForms)
{
    LoadDiagnostics::Instance().SetMode(LoadMode::Strict);
    ResetCharacter();
    TempScript stream("");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "health = 13.5"));
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "scale0 = 1000.0"));
    EXPECT_NO_THROW(CallCharacterLine(stream.stream, "mass = 120.5"));
    EXPECT_EQ(DinoInfo[0].Health0, 13);
    EXPECT_EQ(DinoInfo[0].Scale0, 1000);
    EXPECT_EQ(LoadDiagnostics::Instance().Count(), 0u);
}

// ---------------------------------------------------------------------------
// Section-level and shared-helper characterization for the ScriptParser split.
// These pin the behavior of the entry points the split moves between TUs:
// ReadWeapons/ReadCharacters section scanning and capacity, readBool's exact
// token semantics, and SkipSector's nested-block/marker/EOF policy.
// ---------------------------------------------------------------------------

TEST(ScriptParserSections, WeaponsSectionReadsMinimalEntry)
{
    ResetWeapon();
    TempScript stream(
        "{\n"
        " name = 'Test Gun'\n"
        " land_veloc = 100\n"
        "}\n"
        "}\n");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(ReadWeapons(stream.stream));
    EXPECT_EQ(TotalW, 1);
    EXPECT_STREQ(WeapInfo[0].Name, "Test Gun");
    EXPECT_FLOAT_EQ(WeapInfo[0].Veloc, 100.0f);
    EXPECT_EQ(WeapInfo[0].aqLow, WeapInfo[0].Veloc > WeapInfo[0].VelocAq);
}

TEST(ScriptParserSections, WeaponsSectionRejectsEleventhEntry)
{
    ResetWeapon();
    std::string fixture;
    for (int i = 0; i < 11; i++)
    {
        fixture += "{\n name = 'w";
        fixture += std::to_string(i);
        fixture += "'\n}\n";
    }
    fixture += "}\n";
    TempScript stream(fixture.c_str());
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_THROW(ReadWeapons(stream.stream), std::runtime_error);
}

TEST(ScriptParserSections, CharactersSectionReadsMinimalEntry)
{
    ResetCharacter();
    TempScript stream(
        "{\n"
        " name = 'Test Dino'\n"
        " file = 'models/test.car'\n"
        " ai = 1\n"
        " health = 3\n"
        "}\n"
        "}\n");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(ReadCharacters(stream.stream));
    EXPECT_EQ(TotalC, 1);
    EXPECT_STREQ(DinoInfo[0].Name, "Test Dino");
    EXPECT_EQ(DinoInfo[0].Health0, 3);
}

TEST(DynamicRoster, ParsesBeyondOldAndPatchLimits)
{
    for (int count : {127, 128, 129, 257, 513, 1834,
                     static_cast<int>(CharacterRoster::MaxDefinitions)}) {
        g_CharacterRoster.Reset();
        TotalC = 0;
        std::string text;
        for (int i = 0; i < count; ++i)
            text += "{\n name = 'Duplicate name'\n ai = 1\n}\n";
        text += "}\n";
        TempScript script(text.c_str());
        ASSERT_NO_THROW(ReadCharacters(script.stream));
        EXPECT_EQ(TotalC, count);
        EXPECT_EQ(DinoInfo.size(), count);
        EXPECT_EQ(DinoInfo[count - 1].Scale0, 800);
        EXPECT_EQ(DinoInfo[count - 1].ScaleA, 600);
        ASSERT_NO_THROW(g_CharacterRoster.Finalize());
        EXPECT_EQ(ChInfo.size(), count);
        auto* lastModel = &ChInfo[count - 1];
        EXPECT_THROW(g_CharacterRoster.BeginDefinition(count), std::logic_error);
        EXPECT_EQ(&ChInfo[count - 1], lastModel);
        EXPECT_THROW(DinoInfo[-1], std::out_of_range);
        EXPECT_THROW(DinoInfo[count], std::out_of_range);
    }
    ResetCharacter();
}

TEST(DynamicRoster, EmptyEntriesAndRepeatedSectionsKeepIds)
{
    g_CharacterRoster.Reset();
    TotalC = 0;
    TempScript first("{\n}\n}\n");
    ASSERT_NO_THROW(ReadCharacters(first.stream));
    TempScript second("{\n name = 'Second'\n}\n}\n");
    ASSERT_NO_THROW(ReadCharacters(second.stream));
    EXPECT_EQ(TotalC, 2);
    EXPECT_STREQ(DinoInfo[1].Name, "Second");
    ResetCharacter();
}

TEST(DynamicRoster, RejectsEmptyFinalRosterAndUnterminatedEntry)
{
    g_CharacterRoster.Reset();
    EXPECT_THROW(g_CharacterRoster.Finalize(), std::runtime_error);
    TotalC = 0;
    TempScript bad("{\n name = 'Unterminated'\n");
    EXPECT_THROW(ReadCharacters(bad.stream), std::runtime_error);
    ResetCharacter();
}

TEST(DynamicRoster, MetadataBudgetIsFailClosed)
{
    EXPECT_EQ(CharacterRoster::MetadataBudget, 128u * 1024u * 1024u);
    const size_t entryBytes = sizeof(TDinoInfo) + sizeof(int) + sizeof(TCharacterInfo);
    const size_t expectedCount = (128u * 1024u * 1024u) / (2 * entryBytes);
    CharacterRoster roster;
    for (size_t i = 0; i < expectedCount; ++i)
        ASSERT_NO_THROW(roster.BeginDefinition(roster.size()));
    ASSERT_EQ(roster.size(), static_cast<int>(expectedCount));
    EXPECT_THROW(roster.BeginDefinition(roster.size()), std::length_error);
    EXPECT_EQ(roster.size(), static_cast<int>(expectedCount));
    EXPECT_FALSE(roster.Frozen());
    EXPECT_EQ(roster.Definitions().size(), roster.Aggression().size());
    EXPECT_EQ(roster.Models().size(), 0);
    ASSERT_NO_THROW(roster.Finalize());
    EXPECT_EQ(roster.Models().size(), static_cast<int>(expectedCount));
    EXPECT_TRUE(roster.Frozen());
    std::cout << "Roster boundary: entry bytes=" << entryBytes
              << ", definitions=" << expectedCount << '\n';
}

TEST(DynamicRoster, SpawnLinksGrowAsPairedRecords)
{
    TSpawnGroup group{};
    for (int i = 0; i < 513; ++i) group.links.push_back({i, i % 32});
    ASSERT_EQ(group.links.size(), 513u);
    for (int i = 0; i < 513; ++i) {
        EXPECT_EQ(group.links[i].packType, i);
        EXPECT_EQ(group.links[i].spawnInfo, i % 32);
    }
    group = {};
    EXPECT_TRUE(group.links.empty());
}

TEST(DynamicRoster, TrophyMembershipGrowsWithoutChangingSaveLayout)
{
    ResetCharacter();
    trophyTypeCount = 1;
    trophyType[0] = {};
    trophyType[0].group = 42;
    for (int i = 0; i < 513; ++i) {
        g_CharacterRoster.BeginDefinition(i);
        TotalC = i;
        TempScript unused("");
        CallCharacterLine(unused.stream, "tropgroup = 42");
    }
    ASSERT_EQ(trophyType[0].ctype.size(), 513u);
    EXPECT_EQ(trophyType[0].ctype.back(), 512);
    EXPECT_EQ(sizeof(TTrophyRoom2), 7176u);
    trophyType[0] = {};
    trophyTypeCount = 0;
    ResetCharacter();
}

TEST(ScriptParserCommon, ReadBoolOverloadsParseTrueFalse)
{
    char trueText[] = "TRUE";
    char falseText[] = "FALSE";
    char otherText[] = "maybe";

    BOOL boolResult = false;
    readBool(trueText, boolResult);
    EXPECT_TRUE(boolResult);

    readBool(falseText, boolResult);
    EXPECT_FALSE(boolResult);

    bool cppResult = true;
    readBool(otherText, cppResult);
    EXPECT_TRUE(cppResult);  // unchanged when neither token is present

    readBool(falseText, cppResult);
    EXPECT_FALSE(cppResult);
}

TEST(ScriptParserCommon, SkipSectorConsumesNestedBlock)
{
    TempScript stream(" nested { x }\n}\nafter\n");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(SkipSector(stream.stream));
    char next[64];
    ASSERT_NE(fgets(next, sizeof next, stream.stream), nullptr);
    EXPECT_STREQ(next, "after\n");
}

TEST(ScriptParserCommon, SkipSectorHonoursSectionMarker)
{
    TempScript stream(" data\n//==== end of section\nignored\n");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_NO_THROW(SkipSector(stream.stream));
    char next[64];
    ASSERT_NE(fgets(next, sizeof next, stream.stream), nullptr);
    EXPECT_STREQ(next, "ignored\n");
}

TEST(ScriptParserCommon, SkipSectorHaltsOnUnterminatedBlock)
{
    TempScript stream(" no closing brace\n");
    ASSERT_NE(stream.stream, nullptr);

    EXPECT_THROW(SkipSector(stream.stream), std::runtime_error);
}

// ---------------------------------------------------------------------------
// Duplicate-reader characterization for the parser dedup slice. These pin the
// overwrite/addition filter truth table and the behavior of the reader pairs
// that are folded into shared helpers.
// ---------------------------------------------------------------------------

TEST(ScriptParserOverwriteFilter, TrophyRoomAppliesEveryBlock)
{
    EXPECT_TRUE(OverwriteBlockApplies("overwrite area1", "huntdat/areas/trophy", 0, 0));
    EXPECT_TRUE(OverwriteBlockApplies("addition time2", "huntdat/areas/trophy", 2, 0));
}

TEST(ScriptParserOverwriteFilter, AreaQualifierMatchesSelectedArea)
{
    EXPECT_TRUE(OverwriteBlockApplies("overwrite area1", "huntdat/areas/area1", 0, 0));
    EXPECT_FALSE(OverwriteBlockApplies("overwrite area2", "huntdat/areas/area1", 0, 0));
    EXPECT_TRUE(OverwriteBlockApplies("overwrite area2", "huntdat/areas/area2", 0, 0));
}

TEST(ScriptParserOverwriteFilter, Area10UsesTheArea0Token)
{
    // Legacy grammar: projectName[18] is the area digit; area10 has a
    // non-zero projectName[19] and matches the "area0" token, not "area10".
    EXPECT_TRUE(OverwriteBlockApplies("overwrite area0", "huntdat/areas/area10", 0, 0));
    EXPECT_FALSE(OverwriteBlockApplies("overwrite area10", "huntdat/areas/area10", 0, 0));
    EXPECT_FALSE(OverwriteBlockApplies("overwrite area0", "huntdat/areas/area1", 0, 0));
}

TEST(ScriptParserOverwriteFilter, TimeQualifierMatchesSelectedTime)
{
    EXPECT_TRUE(OverwriteBlockApplies("overwrite time0", "huntdat/areas/area1", 0, 0));
    EXPECT_FALSE(OverwriteBlockApplies("overwrite time0", "huntdat/areas/area1", 1, 0));
    EXPECT_TRUE(OverwriteBlockApplies("overwrite time2", "huntdat/areas/area1", 2, 0));
}

TEST(ScriptParserOverwriteFilter, CharacterQualifierMatchesSelectionMask)
{
    EXPECT_TRUE(OverwriteBlockApplies("overwrite char0", "huntdat/areas/area1", 0, 1 << 10));
    EXPECT_FALSE(OverwriteBlockApplies("overwrite char0", "huntdat/areas/area1", 0, 0));
    EXPECT_TRUE(OverwriteBlockApplies("overwrite char9", "huntdat/areas/area1", 0, 1 << 19));
    EXPECT_FALSE(OverwriteBlockApplies("overwrite char9", "huntdat/areas/area1", 0, 1 << 18));
}

TEST(ScriptParserOverwriteFilter, UnqualifiedBlockAlwaysApplies)
{
    EXPECT_TRUE(OverwriteBlockApplies("overwrite", "huntdat/areas/area1", 1, 0));
    EXPECT_TRUE(OverwriteBlockApplies("addition", "huntdat/areas/area2", 2, 0));
}

TEST(ScriptParserOverwriteFilter, PresentQualifiersAreCombined)
{
    const char* project = "huntdat/areas/area3";
    EXPECT_TRUE(OverwriteBlockApplies("overwrite area3 time1 char2",
                                      project, 1, 1 << 12));
    EXPECT_FALSE(OverwriteBlockApplies("overwrite area3 time1 char2",
                                       project, 0, 1 << 12));
    EXPECT_FALSE(OverwriteBlockApplies("overwrite area3 time1 char2",
                                       project, 1, 0));
}

TEST(ScriptParserReaders, RegionReadersPopulateAndCount)
{
    ResetSpawnGroup();
    TempScript region(" xmin = 10\n xmax = 20\n ymin = 30\n ymax = 40\n}\n");
    ASSERT_NE(region.stream, nullptr);
    EXPECT_NO_THROW(ReadRegion(region.stream));
    EXPECT_EQ(spawnGroup[0].spawnRegionCh, 1);
    EXPECT_EQ(spawnGroup[0].spawnRegion[0].XMin, 10);
    EXPECT_EQ(spawnGroup[0].spawnRegion[0].XMax, 20);
    EXPECT_EQ(spawnGroup[0].spawnRegion[0].YMin, 30);
    EXPECT_EQ(spawnGroup[0].spawnRegion[0].YMax, 40);

    ResetSpawnGroup();
    TempScript avoid(" xmin = 1\n xmax = 2\n ymin = 3\n ymax = 4\n}\n");
    ASSERT_NE(avoid.stream, nullptr);
    EXPECT_NO_THROW(ReadAvoid(avoid.stream));
    EXPECT_EQ(spawnGroup[0].avoidRegionCh, 1);
    EXPECT_EQ(spawnGroup[0].avoidRegion[0].XMin, 1);
    EXPECT_EQ(spawnGroup[0].avoidRegion[0].XMax, 2);
    EXPECT_EQ(spawnGroup[0].avoidRegion[0].YMin, 3);
    EXPECT_EQ(spawnGroup[0].avoidRegion[0].YMax, 4);
}

TEST(ScriptParserReaders, RegionReadersHaltOnMalformedLine)
{
    ResetSpawnGroup();
    TempScript region(" garbage\n}\n");
    ASSERT_NE(region.stream, nullptr);
    EXPECT_THROW(ReadRegion(region.stream), std::runtime_error);
}

TEST(ScriptParserReaders, SpawnInfoReadersPopulateAndCount)
{
    ResetCharacter();
    TempScript character(" spawnratio = 0.5\n spawngroup = 3\n}\n");
    ASSERT_NE(character.stream, nullptr);
    EXPECT_NO_THROW(ReadSpawnInfo(character.stream));
    EXPECT_EQ(DinoInfo[0].SpawnInfoCh, 1);
    EXPECT_FLOAT_EQ(DinoInfo[0].SpawnInfo[0].spawnRatio, 0.5f);
    EXPECT_EQ(DinoInfo[0].SpawnInfo[0].spawnGroup, 3);

    ResetPackType();
    TempScript pack(" spawnratio = 0.25\n spawngroup = 7\n}\n");
    ASSERT_NE(pack.stream, nullptr);
    EXPECT_NO_THROW(ReadSpawnInfoPack(pack.stream));
    EXPECT_EQ(packType[0].SpawnInfoCh, 1);
    EXPECT_FLOAT_EQ(packType[0].SpawnInfo[0].spawnRatio, 0.25f);
    EXPECT_EQ(packType[0].SpawnInfo[0].spawnGroup, 7);
}

TEST(ScriptParserReaders, SpawnInfoReadersHaltOnMalformedLine)
{
    ResetCharacter();
    TempScript character(" garbage\n}\n");
    ASSERT_NE(character.stream, nullptr);
    EXPECT_THROW(ReadSpawnInfo(character.stream), std::runtime_error);

    ResetPackType();
    TempScript pack(" garbage\n}\n");
    ASSERT_NE(pack.stream, nullptr);
    EXPECT_THROW(ReadSpawnInfoPack(pack.stream), std::runtime_error);
}

TEST(ScriptParserReaders, IdleGroupReadersPopulateAndCount)
{
    ResetCharacter();
    TempScript idle(
        " startChance = 0.25\n"
        " endChance = 0.75\n"
        " randomStarting = TRUE\n"
        " randomEnding = FALSE\n"
        " instantRepeat = TRUE\n"
        " anim = 5\n"
        "}\n");
    ASSERT_NE(idle.stream, nullptr);
    EXPECT_NO_THROW(ReadIdleGroupInfo(idle.stream));
    EXPECT_EQ(DinoInfo[0].idleGroupCount, 1);
    EXPECT_FLOAT_EQ(DinoInfo[0].idleGroup[0].start, 0.25f);
    EXPECT_FLOAT_EQ(DinoInfo[0].idleGroup[0].end, 0.75f);
    EXPECT_TRUE(DinoInfo[0].idleGroup[0].startOnAny);
    EXPECT_FALSE(DinoInfo[0].idleGroup[0].endOnAny);
    EXPECT_TRUE(DinoInfo[0].idleGroup[0].instantRepeat);
    EXPECT_EQ(DinoInfo[0].idleGroup[0].count, 1);
    EXPECT_EQ(DinoInfo[0].idleGroup[0].anim[0], 5);

    ResetCharacter();
    TempScript idle2(" startChance = 0.1\n anim = 9\n}\n");
    ASSERT_NE(idle2.stream, nullptr);
    EXPECT_NO_THROW(ReadIdle2GroupInfo(idle2.stream));
    EXPECT_EQ(DinoInfo[0].idle2GroupCount, 1);
    EXPECT_FLOAT_EQ(DinoInfo[0].idle2Group[0].start, 0.1f);
    EXPECT_EQ(DinoInfo[0].idle2Group[0].anim[0], 9);
}

TEST(ScriptParserReaders, IdleGroupReadersHaltOnMalformedLine)
{
    ResetCharacter();
    TempScript idle(" garbage\n}\n");
    ASSERT_NE(idle.stream, nullptr);
    EXPECT_THROW(ReadIdleGroupInfo(idle.stream), std::runtime_error);
}

TEST(ScriptParserReaders, WipeHelpersClearAndResetCounts)
{
    ResetCharacter();
    DinoInfo[0].killTypeCount = 2;
    DinoInfo[0].killType[0].hunteranim = 7;
    DinoInfo[0].killType[1].offset = 3;

    EXPECT_NO_THROW(WipeKillTypes());
    EXPECT_EQ(DinoInfo[0].killTypeCount, 0);
    EXPECT_EQ(DinoInfo[0].killType[0].hunteranim, 0);
    EXPECT_EQ(DinoInfo[0].killType[1].offset, 0);
}

namespace {

namespace fs = std::filesystem;

// Creates a disposable game directory containing only HUNTDAT/_res.txt and
// makes it the process working directory. LoadResourcesScript() reads that
// relative path, so this exercises the production file-open and parse path
// without the deployed game assets.
class ScopedSyntheticHuntdat final
{
public:
    explicit ScopedSyntheticHuntdat(const std::string& resourceText)
    {
        std::error_code ec;
        root = fs::temp_directory_path() /
               ("c2_huntdat_fixture_" + std::to_string(GetCurrentProcessId()));
        fs::remove_all(root, ec);
        fs::create_directories(root / "HUNTDAT", ec);
        std::ofstream out(root / "HUNTDAT" / "_res.txt", std::ios::binary);
        out << resourceText;
        out.close();
        previous = fs::current_path(ec);
        fs::current_path(root, ec);
        // The production parser starts from ProjectName and then re-reads argv.
        // The test runner's argv is not a game launch, so pin it empty for the
        // duration of the fixture; ProjectName below is the stable session input.
        savedArgc = __argc;
        savedArgv = __argv;
        __argc = 0;
        __argv = nullptr;
    }

    ~ScopedSyntheticHuntdat()
    {
        std::error_code ec;
        __argc = savedArgc;
        __argv = savedArgv;
        fs::current_path(previous, ec);
        fs::remove_all(root, ec);
    }

    ScopedSyntheticHuntdat(const ScopedSyntheticHuntdat&) = delete;
    ScopedSyntheticHuntdat& operator=(const ScopedSyntheticHuntdat&) = delete;

private:
    std::filesystem::path root;
    std::filesystem::path previous;
    int savedArgc = 0;
    char** savedArgv = nullptr;
};

void ResetProductionParserState()
{
    g_CharacterRoster.Reset();
    TotalW = 0;
    TotalC = 0;
    strcpy_s(ProjectName, "huntdat/areas/area1");
    g_GameMode = GameMode::Normal;
    ObservMode = 0;
    OptDayNight = 0;
    WeaponPres = 1;
    LoadDiagnostics::Instance().Clear();
    LoadDiagnostics::Instance().SetMode(LoadMode::Lenient);
}

}  // namespace

TEST(SyntheticHuntdatFixture, ProductionParserLoadsMinimalRoster)
{
    ScopedSyntheticHuntdat fixture(
        "weapons {\n"
        "{\n"
        " name = 'Synthetic Rifle'\n"
        "}\n"
        "}\n"
        "characters {\n"
        "{\n"
        " name = 'Synthetic Test Dino'\n"
        "}\n"
        "}\n");

    ResetProductionParserState();
    ASSERT_NO_THROW(LoadResourcesScript());

    EXPECT_EQ(TotalW, 1);
    EXPECT_EQ(TotalC, 1);
    EXPECT_STREQ(WeapInfo[0].Name, "Synthetic Rifle");
    EXPECT_STREQ(DinoInfo[0].Name, "Synthetic Test Dino");
    EXPECT_TRUE(g_CharacterRoster.Frozen());
    EXPECT_EQ(LoadDiagnostics::Instance().Count(), 0u);
    EXPECT_FLOAT_EQ(g_PlayerSettings.walkSpeed, 0.30f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.runSpeed, 0.70f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintSpeedMultiplier, 1.65f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.SprintSpeedLimit(), 1.155f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.swimSpeed, 0.25f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.acceleration, 1.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintAcceleration, 4.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintStaminaDrain, 30.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintStaminaRecovery, 20.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintStaminaRunRecovery, 10.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintRecoveryDelayMs, 600.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintExhaustionPercent, 10.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintRecoveryPercent, 35.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.startAndReverseAcceleration, 4.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.deceleration, 2.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.SpeedLimit(false, false, true), 0.30f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.proneSpeed, 0.12f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.proneEyeHeight, 50.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.proneLowerTimeMs, 350.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.proneRiseTimeMs, 1500.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.backwardSpeedMultiplier, 1.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.JumpVelocity(0.5f), 900.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.landGravity, 3000.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.binocularMin, 1.5f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.binocularMax, 3.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.binocularZoomRate, 1.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.underwaterHealthDrain, 12000.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.mortalFogHealthDrain, 64000.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.healthRegeneration, 4000.0f);
}

TEST(SyntheticHuntdatFixture, PlayerTableLoadsSparseValuesAndRecoversInvalidOnes)
{
    ScopedSyntheticHuntdat fixture(
        "  playertable { // movement only\n"
        "  // a comment with } stays inside the block\n"
        "\n"
        "  swimSpeed = 0.55 // faster than walking\n"
        "  runSpeed = 0.9\n"
        "  sprintSpeedMultiplier = 1.9\n"
        "  sprintSpeedMultiplier = 0.5\n"
        "  sprintAcceleration = 5\n"
        "  sprintAcceleration = -2\n"
        "  walkSpeed = 1e30\n"
        "  startAndReverseAcceleration = 3.5\n"
        "  deceleration = 0\n"
        "  }\n"
        "weapons {\n{\n name = 'Synthetic Rifle'\n}\n}\n"
        "characters {\n{\n name = 'Synthetic Test Dino'\n}\n}\n");

    ResetProductionParserState();
    ASSERT_NO_THROW(LoadResourcesScript());
    EXPECT_EQ(TotalW, 1);
    EXPECT_EQ(TotalC, 1);
    EXPECT_FLOAT_EQ(g_PlayerSettings.walkSpeed, 0.30f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.runSpeed, 0.9f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintSpeedMultiplier, 1.9f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.SprintSpeedLimit(), 1.71f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintAcceleration, 5.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.swimSpeed, 0.55f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.acceleration, 1.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.startAndReverseAcceleration, 3.5f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.deceleration, 0.0f);
}

TEST(SyntheticHuntdatFixture, PlayerTableUsesDataLoadingPolicyAndPublishesOnSuccess)
{
    ScopedSyntheticHuntdat fixture(
        "playertable {\n runSpeed = 0.95\n swimSpeed = nan\n}\n"
        "weapons {\n{\n name = 'Synthetic Rifle'\n}\n}\n"
        "characters {\n{\n name = 'Synthetic Test Dino'\n}\n}\n");

    ResetProductionParserState();
    const auto before = g_PlayerSettings;
    LoadDiagnostics::Instance().SetMode(LoadMode::Strict);
    EXPECT_THROW(LoadResourcesScript(), std::runtime_error);
    EXPECT_FLOAT_EQ(g_PlayerSettings.runSpeed, before.runSpeed);

    ResetProductionParserState();
    ASSERT_NO_THROW(LoadResourcesScript());
    EXPECT_FLOAT_EQ(g_PlayerSettings.runSpeed, 0.95f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.swimSpeed, 0.25f);
}

TEST(SyntheticHuntdatFixture, PlayerTableLoadsAdditionalSettings)
{
    ScopedSyntheticHuntdat fixture(
        "playertable {\n"
        " crouchSpeed = 0.18\n backwardSpeedMultiplier = 0.5\n"
        " proneSpeed = 0.15\n"
        " proneEyeHeight = 65\n proneLowerTimeMs = 400\n proneRiseTimeMs = 1250\n"
        " sprintSpeedMultiplier = 20\n"
        " sprintStaminaDrain = 50\n sprintStaminaRecovery = 40\n sprintStaminaRunRecovery = 5\n"
        " sprintRecoveryDelayMs = 250\n sprintExhaustionPercent = 20\n sprintRecoveryPercent = 50\n"
        " jumpStrength = 700\n landGravity = 2600\n"
        " binocularMin = 2\n binocularMax = 6\n binocularZoomRate = 1.5\n"
        " underwaterHealthDrain = 10000\n mortalFogHealthDrain = 0\n"
        " healthRegeneration = 0.25\n"
        "}\n"
        "weapons {\n{\n name = 'Synthetic Rifle'\n}\n}\n"
        "characters {\n{\n name = 'Synthetic Test Dino'\n}\n}\n");

    ResetProductionParserState();
    LoadDiagnostics::Instance().SetMode(LoadMode::Strict);
    ASSERT_NO_THROW(LoadResourcesScript());
    const auto& settings = g_PlayerSettings;
    EXPECT_FLOAT_EQ(settings.SpeedLimit(false, false, true), 0.18f);
    EXPECT_FLOAT_EQ(settings.proneSpeed, 0.15f);
    EXPECT_FLOAT_EQ(settings.proneEyeHeight, 65.0f);
    EXPECT_FLOAT_EQ(settings.proneLowerTimeMs, 400.0f);
    EXPECT_FLOAT_EQ(settings.proneRiseTimeMs, 1250.0f);
    EXPECT_FLOAT_EQ(settings.backwardSpeedMultiplier, 0.5f);
    EXPECT_FLOAT_EQ(settings.sprintSpeedMultiplier, 20.0f);
    EXPECT_FLOAT_EQ(settings.sprintStaminaDrain, 50.0f);
    EXPECT_FLOAT_EQ(settings.sprintStaminaRecovery, 40.0f);
    EXPECT_FLOAT_EQ(settings.sprintStaminaRunRecovery, 5.0f);
    EXPECT_FLOAT_EQ(settings.sprintRecoveryDelayMs, 250.0f);
    EXPECT_FLOAT_EQ(settings.sprintExhaustionPercent, 20.0f);
    EXPECT_FLOAT_EQ(settings.sprintRecoveryPercent, 50.0f);
    EXPECT_FLOAT_EQ(settings.SprintSpeedLimit(), PlayerSettings::maxMovementSpeed);
    EXPECT_FLOAT_EQ(settings.JumpVelocity(-0.5f), 1050.0f);
    EXPECT_FLOAT_EQ(settings.landGravity, 2600.0f);
    EXPECT_FLOAT_EQ(settings.binocularMin, 2.0f);
    EXPECT_FLOAT_EQ(settings.binocularMax, 6.0f);
    EXPECT_FLOAT_EQ(settings.UpdateBinocularZoom(4.0f, true, false, 1000), 5.5f);
    EXPECT_FLOAT_EQ(settings.underwaterHealthDrain, 10000.0f);
    EXPECT_FLOAT_EQ(settings.mortalFogHealthDrain, 0.0f);
    EXPECT_FLOAT_EQ(settings.healthRegeneration, 0.25f);
    LoadDiagnostics::Instance().SetMode(LoadMode::Lenient);
}

TEST(SyntheticHuntdatFixture, ReversedBinocularBoundsFollowLoadPolicy)
{
    ScopedSyntheticHuntdat fixture(
        "playertable {\n binocularMin = 5\n binocularMax = 2\n"
        " binocularZoomRate = 2\n landGravity = 0\n}\n"
        "weapons {\n{\n name = 'Synthetic Rifle'\n}\n}\n"
        "characters {\n{\n name = 'Synthetic Test Dino'\n}\n}\n");

    ResetProductionParserState();
    ASSERT_NO_THROW(LoadResourcesScript());
    EXPECT_FLOAT_EQ(g_PlayerSettings.binocularMin, 1.5f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.binocularMax, 3.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.binocularZoomRate, 2.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.landGravity, 3000.0f);
}

TEST(SyntheticHuntdatFixture, StrictModeRejectsReversedBinocularBounds)
{
    ScopedSyntheticHuntdat fixture("playertable {\n binocularMin = 5\n binocularMax = 2\n}\n");
    ResetProductionParserState();
    LoadDiagnostics::Instance().SetMode(LoadMode::Strict);
    EXPECT_THROW(LoadResourcesScript(), std::runtime_error);
    LoadDiagnostics::Instance().SetMode(LoadMode::Lenient);
}

TEST(SyntheticHuntdatFixture, InvalidStaminaThresholdsFollowLoadPolicy)
{
    ScopedSyntheticHuntdat fixture(
        "playertable {\n sprintExhaustionPercent = 60\n sprintRecoveryPercent = 50\n"
        " sprintStaminaDrain = 45\n proneEyeHeight = 120\n proneRiseTimeMs = -1\n}\n"
        "weapons {\n{\n name = 'Synthetic Rifle'\n}\n}\n"
        "characters {\n{\n name = 'Synthetic Test Dino'\n}\n}\n");

    ResetProductionParserState();
    ASSERT_NO_THROW(LoadResourcesScript());
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintExhaustionPercent, 10.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintRecoveryPercent, 35.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.sprintStaminaDrain, 45.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.proneEyeHeight, 50.0f);
    EXPECT_FLOAT_EQ(g_PlayerSettings.proneRiseTimeMs, 1500.0f);
}

TEST(SyntheticHuntdatFixture, StrictModeRejectsEqualStaminaThresholds)
{
    ScopedSyntheticHuntdat fixture(
        "playertable {\n sprintExhaustionPercent = 50\n sprintRecoveryPercent = 50\n}\n");
    ResetProductionParserState();
    LoadDiagnostics::Instance().SetMode(LoadMode::Strict);
    EXPECT_THROW(LoadResourcesScript(), std::runtime_error);
    LoadDiagnostics::Instance().SetMode(LoadMode::Lenient);
}

TEST(PlayerSprintTest, UsesConfiguredRatesDelayAndThresholds)
{
    PlayerSettings settings;
    settings.sprintStaminaDrain = 50.0f;
    settings.sprintStaminaRecovery = 40.0f;
    settings.sprintStaminaRunRecovery = 5.0f;
    settings.sprintRecoveryDelayMs = 250.0f;
    settings.sprintExhaustionPercent = 20.0f;
    settings.sprintRecoveryPercent = 50.0f;
    PlayerSprint sprint;

    ASSERT_TRUE(sprint.Advance(settings, 1000, true, true, true));
    EXPECT_DOUBLE_EQ(sprint.StaminaPercent(), 50.0);
    EXPECT_FALSE(sprint.Advance(settings, 450, false, true, true));
    EXPECT_DOUBLE_EQ(sprint.StaminaPercent(), 51.0);
    EXPECT_FALSE(sprint.Advance(settings, 100, false, true, false));
    EXPECT_DOUBLE_EQ(sprint.StaminaPercent(), 55.0);

    EXPECT_FALSE(sprint.Advance(settings, 700, true, true, true));
    EXPECT_DOUBLE_EQ(sprint.StaminaPercent(), 20.0);
    EXPECT_TRUE(sprint.Exhausted());
    EXPECT_FALSE(sprint.Advance(settings, 999, false, true, true));
    EXPECT_TRUE(sprint.Exhausted());
    EXPECT_FALSE(sprint.Advance(settings, 1, false, true, true));
    EXPECT_FALSE(sprint.Exhausted());
    EXPECT_DOUBLE_EQ(sprint.StaminaPercent(), 50.0);
    EXPECT_TRUE(sprint.Advance(settings, 16, true, true, true));
}

TEST(PlayerSprintTest, ShortBurstsPreserveRunningAndDelayRecovery)
{
    const PlayerSettings settings;
    PlayerSprint sprint;
    EXPECT_FALSE(sprint.Advance(settings, 200, true, false, false));
    EXPECT_EQ(sprint.StaminaPercent(), 100.0);

    EXPECT_TRUE(sprint.Advance(settings, 500, true, true, true));
    EXPECT_EQ(sprint.StaminaPercent(), 85.0);
    EXPECT_GT(sprint.AimSway(), 0.0f);
    EXPECT_FALSE(sprint.Advance(settings, 600, false, true, true));
    EXPECT_EQ(sprint.StaminaPercent(), 85.0);
    EXPECT_FALSE(sprint.Exhausted());

    auto walking = sprint;
    EXPECT_FALSE(sprint.Advance(settings, 100, false, true, true));
    EXPECT_FALSE(walking.Advance(settings, 100, false, true, false));
    EXPECT_EQ(sprint.StaminaPercent(), 86.0);
    EXPECT_EQ(walking.StaminaPercent(), 87.0);
}

TEST(PlayerSprintTest, ExhaustionLocksUntilRecoveryAndRequiresRelease)
{
    const PlayerSettings settings;
    PlayerSprint sprint;
    EXPECT_TRUE(sprint.Advance(settings, 1000, true, true, true));
    EXPECT_TRUE(sprint.Advance(settings, 1000, true, true, true));
    EXPECT_FALSE(sprint.Advance(settings, 1000, true, true, true));
    EXPECT_TRUE(sprint.Exhausted());
    EXPECT_EQ(sprint.StaminaPercent(), settings.sprintExhaustionPercent);
    EXPECT_FLOAT_EQ(sprint.AimSway(), 0.8f);

    EXPECT_FALSE(sprint.Advance(settings, 850, true, true, true));
    EXPECT_FALSE(sprint.Advance(settings, 999, true, true, true));
    EXPECT_TRUE(sprint.Exhausted());
    EXPECT_FALSE(sprint.Advance(settings, 1, true, true, true));
    EXPECT_FALSE(sprint.Exhausted());
    EXPECT_EQ(sprint.StaminaPercent(), settings.sprintRecoveryPercent);
    EXPECT_FLOAT_EQ(sprint.AimSway(), 0.0f);
    EXPECT_FALSE(sprint.Advance(settings, 16, true, true, true));
    EXPECT_FALSE(sprint.Advance(settings, 16, false, true, true));
    EXPECT_TRUE(sprint.Advance(settings, 16, true, true, true));
}

TEST(PlayerSprintTest, SmallDownhillGapsKeepForwardSprintSpeed)
{
    PlayerSettings settings;
    settings.sprintSpeedMultiplier = 3.0f;
    const float sprintSpeed = settings.SprintSpeedLimit();
    PlayerSprint sprint;
    float speed = sprintSpeed;
    constexpr float standingHeight = 220.0f;
    constexpr float landingHeight = 211.0f;
    EXPECT_FALSE(sprint.CanSprintAtHeight(landingHeight, standingHeight));
    for (float clearance : {0.0f, 64.0f, 96.0f, 127.0f, 83.0f, 24.0f, -2.0f}) {
        sprint.UpdateGroundSupport(clearance, clearance > 0.0f ? -150.0f : 0.0f);
        const float headHeight = clearance < 0.0f ? landingHeight : standingHeight;
        const bool sprinting = sprint.Advance(
            settings, 8, true, sprint.CanSprintAtHeight(headHeight, standingHeight), true);
        ASSERT_TRUE(sprinting);
        speed = settings.UpdateAxisSpeed(speed, true, false, 0.008f,
                                        sprinting ? sprintSpeed : settings.runSpeed,
                                        settings.backwardSpeedMultiplier, sprinting);
        EXPECT_FLOAT_EQ(speed, sprintSpeed);
    }
    EXPECT_LT(sprint.StaminaPercent(), 100.0);
    EXPECT_FALSE(sprint.CanSprintAtHeight(110.0f, standingHeight));
    EXPECT_FALSE(sprint.Advance(settings, 8, false, true, true));
    EXPECT_FALSE(sprint.CanSprintAtHeight(landingHeight, standingHeight));
}

TEST(PlayerSprintTest, JumpsAndLargeDropsWaitForGroundContact)
{
    const PlayerSettings settings;
    PlayerSprint sprint;
    sprint.LeaveGround();
    sprint.UpdateGroundSupport(4.0f, -100.0f);
    EXPECT_FALSE(sprint.Advance(settings, 8, true, true, true));
    EXPECT_EQ(sprint.StaminaPercent(), 100.0);

    sprint.UpdateGroundSupport(0.0f, 0.0f);
    EXPECT_TRUE(sprint.Advance(settings, 8, true, true, true));

    sprint.UpdateGroundSupport(128.0f, -500.0f);
    EXPECT_FALSE(sprint.Advance(settings, 8, true, true, true));
    sprint.UpdateGroundSupport(8.0f, -600.0f);
    EXPECT_FALSE(sprint.Advance(settings, 8, true, true, true));
    sprint.UpdateGroundSupport(-2.0f, 0.0f);
    EXPECT_TRUE(sprint.Advance(settings, 8, true, true, true));
}

TEST(PlayerSettingsTest, AxisUsesStartReverseAccelerationAndBraking)
{
    PlayerSettings settings;
    settings.acceleration = 2.0f;
    settings.startAndReverseAcceleration = 3.0f;
    settings.deceleration = 4.0f;
    const float limit = settings.runSpeed;

    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0.0f, true, false, 0.1f, limit), 0.30f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(-0.20f, false, true, 0.1f, limit), -0.40f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0.10f, false, true, 0.1f, limit), -0.20f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0.50f, false, false, 0.1f, limit), 0.10f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(-0.20f, false, false, 0.1f, limit), 0.0f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0.0f, true, true, 0.1f, limit), 0.0f);
}

TEST(PlayerSettingsTest, SprintHasItsOwnForwardAcceleration)
{
    PlayerSettings settings;
    settings.sprintSpeedMultiplier = 3.0f;
    settings.startAndReverseAcceleration = 2.0f;
    const float sprintLimit = settings.SprintSpeedLimit();

    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0.70f, true, false, 0.35f, sprintLimit,
                                            1.0f, true), sprintLimit);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0.30f, true, false, 0.35f, settings.runSpeed),
                    0.65f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0.0f, true, false, 0.1f, sprintLimit,
                                            1.0f, true), 0.20f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(-0.5f, true, false, 0.1f, sprintLimit,
                                            1.0f, true), -0.30f);

    settings.sprintAcceleration = 2.5f;
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0.70f, true, false, 0.2f, sprintLimit,
                                            1.0f, true), 1.20f);
}

TEST(PlayerSettingsTest, SwimSpeedIsIndependentOfEitherLandLimit)
{
    PlayerSettings settings;
    settings.swimSpeed = 0.90f;
    EXPECT_FLOAT_EQ(settings.SpeedLimit(true, false), 0.90f);
    EXPECT_FLOAT_EQ(settings.SpeedLimit(true, true), 0.90f);
    EXPECT_FLOAT_EQ(settings.SpeedLimit(false, false), 0.30f);
    EXPECT_FLOAT_EQ(settings.SpeedLimit(false, true), 0.70f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0.50f, true, false, 0.5f,
                                             settings.SpeedLimit(true, false)), 0.90f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(-0.90f, false, true, 0.1f,
                                             settings.SpeedLimit(false, false)), -0.30f);
}

TEST(PlayerSettingsTest, CrouchInheritsWalkAndBackwardSpeedHasItsOwnCap)
{
    PlayerSettings settings;
    settings.walkSpeed = 0.44f;
    EXPECT_FLOAT_EQ(settings.SpeedLimit(false, false, true), 0.44f);
    settings.crouchSpeed = 0.12f;
    EXPECT_FLOAT_EQ(settings.SpeedLimit(false, true, true), 0.12f);
    EXPECT_FLOAT_EQ(settings.SpeedLimit(true, false, true), 0.25f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0, false, true, 1.0f, 0.70f, 0.5f), -0.35f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(0, true, false, 1.0f, 0.70f, 0.5f), 0.70f);
    EXPECT_FLOAT_EQ(settings.UpdateAxisSpeed(-8, false, true, 1.0f, 8.0f, 2.0f), -8.0f);
}

TEST(PlayerSettingsTest, ProneSpeedCapsDiagonalMovement)
{
    PlayerSettings settings;
    const float speed = settings.proneSpeed;
    EXPECT_FLOAT_EQ(settings.ProneMovementScale(0.0f, speed), 1.0f);
    EXPECT_FLOAT_EQ(settings.ProneMovementScale(speed / 2.0f, -speed / 2.0f), 1.0f);
    const float scale = settings.ProneMovementScale(-speed, speed);
    EXPECT_FLOAT_EQ(std::hypot(-speed * scale, speed * scale), speed);
    settings.proneSpeed = 0.0f;
    EXPECT_FLOAT_EQ(settings.ProneMovementScale(0.0f, 0.0f), 1.0f);
}

TEST(PlayerSettingsTest, BinocularRateUsesStockStepsAndClampsBothBounds)
{
    PlayerSettings settings;
    EXPECT_FLOAT_EQ(settings.UpdateBinocularZoom(2.0f, true, false, 1000), 2.5f);
    EXPECT_FLOAT_EQ(settings.UpdateBinocularZoom(2.0f, false, true, 1000), 1.5f);
    settings.binocularMin = 2.0f;
    settings.binocularMax = 4.0f;
    settings.binocularZoomRate = 2.0f;
    EXPECT_FLOAT_EQ(settings.UpdateBinocularZoom(3.0f, true, false, 1000), 4.0f);
    EXPECT_FLOAT_EQ(settings.UpdateBinocularZoom(3.0f, false, true, 1000), 2.0f);
    settings.binocularZoomRate = 0.0f;
    EXPECT_FLOAT_EQ(settings.UpdateBinocularZoom(3.0f, true, false, 1000), 3.0f);
}

TEST(PlayerSettingsTest, HealthRatesRetainFractionsAndBoundLethalSteps)
{
    PlayerHealthRate slowRate;
    EXPECT_EQ(slowRate.Advance(0.5f, 1000, 10), 0);
    EXPECT_EQ(slowRate.Advance(0.5f, 1000, 10), 1);

    PlayerHealthRate water;
    PlayerHealthRate regeneration;
    const PlayerSettings defaults;
    EXPECT_EQ(water.Advance(defaults.underwaterHealthDrain, 17, 10000)
        - regeneration.Advance(defaults.healthRegeneration, 17, 10000), 136);
    EXPECT_EQ(water.Advance(defaults.underwaterHealthDrain, 17, 204), 204);
    EXPECT_EQ(water.Advance(defaults.underwaterHealthDrain, 17, 10), 10);
    EXPECT_EQ(regeneration.Advance((std::numeric_limits<float>::max)(), 1000, 20), 20);
    EXPECT_EQ(regeneration.Advance(defaults.healthRegeneration, 1000, 0), 0);
}

TEST(SyntheticHuntdatFixture, ProductionParserRejectsOutOfRangeAiFamily)
{
    ScopedSyntheticHuntdat fixture(
        "weapons {\n"
        "{\n"
        " name = 'Synthetic Rifle'\n"
        "}\n"
        "}\n"
        "characters {\n"
        "{\n"
        " name = 'Bad Family'\n"
        " ai = 999\n"
        "}\n"
        "}\n");

    ResetProductionParserState();
    EXPECT_THROW(LoadResourcesScript(), std::runtime_error);
    EXPECT_FALSE(g_CharacterRoster.Frozen());
}
