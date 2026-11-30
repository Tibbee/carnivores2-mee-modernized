#include <gtest/gtest.h>
#include "Hunt.h"
#include "wav_fixture.h"
#include <filesystem>
#include <fstream>
bool LoadWave(SoundFX&,const std::string&);

class MenuWaveTest : public ::testing::Test {
protected:
    std::filesystem::path path;
    void SetUp() override {
        path=std::filesystem::temp_directory_path()/
            ("c2-menu-wave-"+std::to_string(GetCurrentProcessId())+".wav");
    }
    void TearDown() override {std::error_code e;std::filesystem::remove(path,e);}
    void Write(const std::string& data) {std::ofstream f(path,std::ios::binary);f.write(data.data(),data.size());}
};
TEST_F(MenuWaveTest, ValidAndNormalizedStockSoundsLoadExactly) {
    Write(wav_fixture::Pcm16({123,-456}));SoundFX s;
    ASSERT_TRUE(LoadWave(s,path.string()));ASSERT_EQ(s.m_Length,4u);
    EXPECT_EQ(s.m_Data[0],123);EXPECT_EQ(s.m_Data[1],-456);EXPECT_EQ(s.m_Frequency,22050u);

    Write(wav_fixture::Pcm16({100,300,200,400,300,500,400,600},2,44100));SoundFX stereo;
    ASSERT_TRUE(LoadWave(stereo,path.string()));ASSERT_EQ(stereo.m_Length,4u);
    EXPECT_EQ(stereo.m_Data[0],200);EXPECT_EQ(stereo.m_Data[1],400);EXPECT_EQ(stereo.m_Frequency,22050u);
}
TEST_F(MenuWaveTest, RejectedWaveformsLeaveTheExistingSoundUntouched) {
    SoundFX s;s.m_Data=new int16_t[1]{42};s.m_Length=2;auto* original=s.m_Data;
    const auto valid=wav_fixture::Pcm16({123,-456});
    for(size_t n=0;n<valid.size();++n) {
        Write(valid.substr(0,n));EXPECT_FALSE(LoadWave(s,path.string()))<<n;
        EXPECT_EQ(s.m_Data,original);EXPECT_EQ(s.m_Length,2u);EXPECT_EQ(s.m_Data[0],42);
    }
    Write(wav_fixture::Riff(wav_fixture::Format()));EXPECT_FALSE(LoadWave(s,path.string()));

    // An odd 16-bit payload is rejected; a padded 8-bit payload decodes safely.
    Write(wav_fixture::Riff(wav_fixture::Format()+wav_fixture::Chunk("data","x")));
    SoundFX odd;EXPECT_FALSE(LoadWave(odd,path.string()));EXPECT_EQ(odd.m_Data,nullptr);
    Write(wav_fixture::Riff(wav_fixture::Format(1,8)+wav_fixture::Chunk("data",std::string("\x80",1))));
    ASSERT_TRUE(LoadWave(odd,path.string()));ASSERT_EQ(odd.m_Length,2u);EXPECT_EQ(odd.m_Data[0],0);
}
TEST_F(MenuWaveTest, EmptySoundCopyIsInitializedAndValidCopyIsIndependent) {
    SoundFX empty;SoundFX copy(empty);EXPECT_EQ(copy.m_Data,nullptr);EXPECT_EQ(copy.m_Length,0u);
    Write(wav_fixture::Pcm16({123,-456}));ASSERT_TRUE(LoadWave(empty,path.string()));
    SoundFX populated(empty);EXPECT_NE(populated.m_Data,empty.m_Data);
    EXPECT_EQ(populated.m_Length,empty.m_Length);EXPECT_EQ(populated.m_Data[1],-456);
}

TEST_F(MenuWaveTest, SoundFXCopyAndMoveAssignmentPreserveOwnership) {
    Write(wav_fixture::Pcm16({111, -222}));
    SoundFX src;
    ASSERT_TRUE(LoadWave(src, path.string()));

    SoundFX dst;
    dst.m_Data = new int16_t[1]{99};
    dst.m_Length = 2u;

    dst = src;
    EXPECT_NE(dst.m_Data, src.m_Data);
    ASSERT_EQ(dst.m_Length, 4u);
    EXPECT_EQ(dst.m_Data[0], 111);
    EXPECT_EQ(dst.m_Data[1], -222);

    // Self-assignment must leave data intact.
    auto* beforeSelf = dst.m_Data;
    dst = dst;
    EXPECT_EQ(dst.m_Data, beforeSelf);
    EXPECT_EQ(dst.m_Data[0], 111);

    SoundFX moved(std::move(dst));
    EXPECT_EQ(dst.m_Data, nullptr);
    EXPECT_EQ(dst.m_Length, 0u);
    ASSERT_NE(moved.m_Data, nullptr);
    EXPECT_EQ(moved.m_Data[1], -222);

    SoundFX moveAssigned;
    moveAssigned = std::move(moved);
    EXPECT_EQ(moved.m_Data, nullptr);
    EXPECT_EQ(moved.m_Length, 0u);
    ASSERT_NE(moveAssigned.m_Data, nullptr);
    EXPECT_EQ(moveAssigned.m_Data[0], 111);
}

TEST(MenuPictureTest, PictureCopySelfAndMoveAssignmentPreserveOwnership) {
    Picture src;
    src.m_Width = 2;
    src.m_Height = 2;
    src.m_Data = new uint16_t[4]{1, 2, 3, 4};

    Picture dst;
    dst.m_Width = 1;
    dst.m_Height = 1;
    dst.m_Data = new uint16_t[1]{99};

    dst = src;
    EXPECT_NE(dst.m_Data, src.m_Data);
    EXPECT_EQ(dst.m_Width, 2u);
    EXPECT_EQ(dst.m_Height, 2u);
    EXPECT_EQ(dst.m_Data[3], 4u);

    auto* beforeSelf = dst.m_Data;
    dst = dst;
    EXPECT_EQ(dst.m_Data, beforeSelf);
    EXPECT_EQ(dst.m_Data[0], 1u);

    Picture moved(std::move(dst));
    EXPECT_EQ(dst.m_Data, nullptr);
    EXPECT_EQ(dst.m_Width, 0u);
    EXPECT_EQ(dst.m_Height, 0u);
    ASSERT_NE(moved.m_Data, nullptr);
    EXPECT_EQ(moved.m_Data[2], 3u);

    Picture moveAssigned;
    moveAssigned = std::move(moved);
    EXPECT_EQ(moved.m_Data, nullptr);
    ASSERT_NE(moveAssigned.m_Data, nullptr);
    EXPECT_EQ(moveAssigned.m_Data[1], 2u);
}
