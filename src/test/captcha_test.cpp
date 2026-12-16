#include "test.h"

#include <base/fs.h>
#include <base/io.h>
#include <base/str.h>

#include <engine/shared/datafile.h>
#include <engine/storage.h>

#include <game/mapitems.h>
#include <game/server/components/captcha/captcha_gate.h>
#include <game/server/components/captcha/captcha_map.h>
#include <game/server/components/captcha/captcha_session.h>

#include <gtest/gtest.h>

#include <cstring>
#include <iterator>
#include <string>
#include <vector>

static std::string by_utf8xbot_ReadFile(const char *pPath)
{
	IOHANDLE File = io_open(pPath, IOFLAG_READ);
	if(!File)
		return std::string();
	char aBuf[4096];
	int Read = io_read(File, aBuf, sizeof(aBuf) - 1);
	io_close(File);
	if(Read < 0)
		Read = 0;
	aBuf[Read] = 0;
	return std::string(aBuf);
}

TEST(Captcha, LobbyMapInFreshServerStorage)
{
	CTestInfo Info;
	Info.m_DeleteTestStorageFilesOnSuccess = true;
	auto pStorage = Info.CreateTestStorage();
	ASSERT_NE(pStorage, nullptr);
	ASSERT_FALSE(pStorage->FolderExists("maps", IStorage::TYPE_SAVE));

	// The first launch must create the directory; the next must reuse it.
	ASSERT_TRUE(CCaptchaMap::Generate(pStorage.get(), "captcha_lobby"));
	ASSERT_TRUE(pStorage->FileExists("maps/captcha_lobby.map", IStorage::TYPE_SAVE));
	ASSERT_TRUE(CCaptchaMap::Generate(pStorage.get(), "captcha_lobby"));

	CDataFileReader Reader;
	ASSERT_TRUE(Reader.Open(pStorage.get(), "maps/captcha_lobby.map", IStorage::TYPE_SAVE));
	EXPECT_NE(Reader.FindItem(MAPITEMTYPE_LAYER, 0), nullptr);
}

TEST(Captcha, CodeGeneration)
{
	CCaptchaSession Session;
	Session.by_utf8xbot_A(6);
	EXPECT_EQ((int)strlen(Session.by_utf8xbot_B()), 6);
	for(const char *p = Session.by_utf8xbot_B(); *p; p++)
		EXPECT_TRUE(*p >= '0' && *p <= '9');

	Session.by_utf8xbot_A(0);
	EXPECT_EQ((int)strlen(Session.by_utf8xbot_B()), 1);
	Session.by_utf8xbot_A(99);
	EXPECT_EQ((int)strlen(Session.by_utf8xbot_B()), 15);
}

TEST(Captcha, CheckAnswer)
{
	CCaptchaSession Session;
	Session.by_utf8xbot_A(6);
	char aCode[16];
	str_copy(aCode, Session.by_utf8xbot_B(), sizeof(aCode));

	EXPECT_TRUE(Session.by_utf8xbot_H(aCode));

	char aPadded[32];
	str_format(aPadded, sizeof(aPadded), "  %s  ", aCode);
	EXPECT_TRUE(Session.by_utf8xbot_H(aPadded));

	char aTooLong[32];
	str_format(aTooLong, sizeof(aTooLong), "%s7", aCode);
	EXPECT_FALSE(Session.by_utf8xbot_H(aTooLong));

	char aWrong[16];
	str_copy(aWrong, aCode, sizeof(aWrong));
	aWrong[0] = (aWrong[0] == '0') ? '1' : '0';
	EXPECT_FALSE(Session.by_utf8xbot_H(aWrong));

	EXPECT_FALSE(Session.by_utf8xbot_H(nullptr));
}

TEST(Captcha, AttemptLimit)
{
	CCaptchaSession Session;
	Session.by_utf8xbot_A(4);
	Session.by_utf8xbot_D(0, 0);
	for(int i = 0; i < 20; i++)
		EXPECT_TRUE(Session.by_utf8xbot_M((int64_t)i, 0));
	EXPECT_FALSE(Session.by_utf8xbot_M(21, 0));
}

TEST(Captcha, AttemptRateLimit)
{
	CCaptchaSession Session;
	Session.by_utf8xbot_A(4);
	Session.by_utf8xbot_D(0, 0);
	EXPECT_TRUE(Session.by_utf8xbot_M(100, 50));
	EXPECT_FALSE(Session.by_utf8xbot_M(110, 50));
	EXPECT_TRUE(Session.by_utf8xbot_M(140, 50));
}

TEST(Captcha, Timeout)
{
	CCaptchaSession Session;
	Session.by_utf8xbot_A(4);
	Session.by_utf8xbot_D(0, 0);
	EXPECT_FALSE(Session.by_utf8xbot_G(100, 50, 2));
	EXPECT_TRUE(Session.by_utf8xbot_G(101, 50, 2));
}

TEST(Captcha, WhitelistFormatAndDedup)
{
	CTestInfo Info;
	CCaptchaSession::WriteWhitelist(Info.m_aFilename, "1.2.3.4", 1000, 0, 0);
	CCaptchaSession::WriteWhitelist(Info.m_aFilename, "1.2.3.4", 2000, 0, 0);

	std::string Content = by_utf8xbot_ReadFile(Info.m_aFilename);
	EXPECT_NE(Content.find("1.2.3.4 2000"), std::string::npos);
	EXPECT_EQ(Content.find("1000"), std::string::npos);

	int Lines = 0;
	for(char c : Content)
		if(c == '\n')
			Lines++;
	EXPECT_EQ(Lines, 1);

	EXPECT_FALSE(fs_remove(Info.m_aFilename));
}

TEST(Captcha, WhitelistTtl)
{
	CTestInfo Info;
	CCaptchaSession::WriteWhitelist(Info.m_aFilename, "9.9.9.9", 1000, 0, 3600);

	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(Info.m_aFilename, "9.9.9.9", 1000, 3600));
	EXPECT_FALSE(CCaptchaSession::IsWhitelisted(Info.m_aFilename, "9.9.9.9", 5000, 3600));
	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(Info.m_aFilename, "9.9.9.9", 5000, 0));
	EXPECT_FALSE(CCaptchaSession::IsWhitelisted(Info.m_aFilename, "8.8.8.8", 1000, 3600));

	EXPECT_FALSE(fs_remove(Info.m_aFilename));
}

TEST(Captcha, WhitelistRefreshesWithinSameSecond)
{
	CTestInfo Info;
	EXPECT_FALSE(CCaptchaSession::IsWhitelisted(Info.m_aFilename, "1.2.3.4", 1000, 3600));
	CCaptchaSession::WriteWhitelist(Info.m_aFilename, "1.2.3.4", 1000, 0, 3600);
	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(Info.m_aFilename, "1.2.3.4", 1000, 3600));

	EXPECT_FALSE(fs_remove(Info.m_aFilename));
}

TEST(Captcha, WhitelistRejectsFutureTimestamp)
{
	CTestInfo Info;
	CCaptchaSession::WriteWhitelist(Info.m_aFilename, "1.2.3.4", 2000, 0, 3600);
	EXPECT_FALSE(CCaptchaSession::IsWhitelisted(Info.m_aFilename, "1.2.3.4", 1000, 3600));

	EXPECT_FALSE(fs_remove(Info.m_aFilename));
}

TEST(Captcha, WhitelistSizeCap)
{
	CTestInfo Info;
	CCaptchaSession::WriteWhitelist(Info.m_aFilename, "1.1.1.1", 1, 3, 0);
	CCaptchaSession::WriteWhitelist(Info.m_aFilename, "2.2.2.2", 2, 3, 0);
	CCaptchaSession::WriteWhitelist(Info.m_aFilename, "3.3.3.3", 3, 3, 0);
	CCaptchaSession::WriteWhitelist(Info.m_aFilename, "4.4.4.4", 4, 3, 0);
	CCaptchaSession::WriteWhitelist(Info.m_aFilename, "5.5.5.5", 5, 3, 0);

	std::string Content = by_utf8xbot_ReadFile(Info.m_aFilename);
	int Lines = 0;
	for(char c : Content)
		if(c == '\n')
			Lines++;
	EXPECT_EQ(Lines, 3);
	EXPECT_EQ(Content.find("1.1.1.1"), std::string::npos);
	EXPECT_EQ(Content.find("2.2.2.2"), std::string::npos);
	EXPECT_NE(Content.find("5.5.5.5"), std::string::npos);

	EXPECT_FALSE(fs_remove(Info.m_aFilename));
}

TEST(Captcha, WhitelistBatchRefreshesAndPrunes)
{
	CTestInfo Info;
	const char *pPath = Info.m_aFilename;
	CCaptchaSession::WriteWhitelist(pPath, "192.0.2.1", 99, 0, 0);
	CCaptchaSession::WriteWhitelist(pPath, "192.0.2.2", 100, 0, 0);
	CCaptchaSession::WriteWhitelist(pPath, "192.0.2.3", 101, 0, 0);
	// Prime the cache in the same second as the batch.
	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.1", 110, 0));

	EXPECT_TRUE(CCaptchaSession::WriteWhitelistBatch(pPath, {"192.0.2.4", "192.0.2.5", "192.0.2.4", "192.0.2.3"}, 110, 0, 10));
	std::string Content = by_utf8xbot_ReadFile(pPath);
	std::erase(Content, '\r');
	EXPECT_EQ(Content, "192.0.2.2 100\n192.0.2.5 110\n192.0.2.4 110\n192.0.2.3 110\n");
	EXPECT_FALSE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.1", 110, 0));
	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.5", 110, 10));
	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.3", 120, 10));
	EXPECT_FALSE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.3", 121, 10));

	EXPECT_FALSE(fs_remove(pPath));
}

TEST(Captcha, WhitelistBatchCapsAfterDeduplication)
{
	CTestInfo Info;
	const char *pPath = Info.m_aFilename;
	CCaptchaSession::WriteWhitelist(pPath, "192.0.2.1", 100, 2, 0);
	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.1", 110, 0));

	EXPECT_TRUE(CCaptchaSession::WriteWhitelistBatch(pPath, {"192.0.2.2", "192.0.2.3", "192.0.2.3"}, 110, 2, 0));
	EXPECT_FALSE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.1", 110, 0));
	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.2", 110, 0));
	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.3", 110, 0));
	std::string Content = by_utf8xbot_ReadFile(pPath);
	std::erase(Content, '\r');
	EXPECT_EQ(Content, "192.0.2.2 110\n192.0.2.3 110\n");

	EXPECT_FALSE(fs_remove(pPath));
}

TEST(Captcha, WhitelistBatchEmptyOrInvalidDoesNotChangeFile)
{
	CTestInfo Info;
	const char *pPath = Info.m_aFilename;
	CCaptchaSession::WriteWhitelist(pPath, "192.0.2.1", 100, 0, 0);
	const std::string Original = by_utf8xbot_ReadFile(pPath);
	EXPECT_FALSE(Original.empty());

	EXPECT_TRUE(CCaptchaSession::WriteWhitelistBatch(pPath, {}, 110, 0, 1));
	EXPECT_EQ(by_utf8xbot_ReadFile(pPath), Original);
	EXPECT_FALSE(CCaptchaSession::WriteWhitelistBatch(pPath, {"192.0.2.2", ""}, 110, 0, 1));
	EXPECT_EQ(by_utf8xbot_ReadFile(pPath), Original);

	EXPECT_FALSE(fs_remove(pPath));
}

TEST(Captcha, WhitelistBatchWriteFailurePreservesFileAndCache)
{
	CTestInfo Info;
	const char *pPath = Info.m_aFilename;
	CCaptchaSession::WriteWhitelist(pPath, "192.0.2.1", 100, 1, 0);
	const std::string Original = by_utf8xbot_ReadFile(pPath);
	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.1", 110, 0));

	// A directory at the temporary file path fails even for privileged test users.
	const std::string TempPath = std::string(pPath) + ".tmp";
	ASSERT_FALSE(fs_makedir(TempPath.c_str()));
	EXPECT_FALSE(CCaptchaSession::WriteWhitelistBatch(pPath, {"192.0.2.2"}, 110, 1, 0));
	EXPECT_EQ(by_utf8xbot_ReadFile(pPath), Original);
	EXPECT_TRUE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.1", 110, 0));
	EXPECT_FALSE(CCaptchaSession::IsWhitelisted(pPath, "192.0.2.2", 110, 0));

	EXPECT_FALSE(fs_removedir(TempPath.c_str()));
	EXPECT_FALSE(fs_remove(pPath));
}

TEST(Captcha, GateConcurrencyAndQueue)
{
	CCaptchaGate Gate;
	Gate.by_utf8xbot_7413();
	Gate.m_NumDigits = 4;

	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(0, 0, 2, 10), (int)CCaptchaGate::ADMIT_ACTIVATED);
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(1, 0, 2, 10), (int)CCaptchaGate::ADMIT_ACTIVATED);
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(2, 0, 2, 10), (int)CCaptchaGate::ADMIT_QUEUED);

	EXPECT_EQ(Gate.by_utf8xbot_9054_active_count(), 2);
	EXPECT_TRUE(Gate.by_utf8xbot_9053_is_active(0));
	EXPECT_FALSE(Gate.by_utf8xbot_9053_is_active(2));
	EXPECT_EQ(Gate.by_utf8xbot_1927(2), 1);
}

TEST(Captcha, GateQueueOverflowAndPromote)
{
	CCaptchaGate Gate;
	Gate.by_utf8xbot_7413();
	Gate.m_NumDigits = 4;

	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(0, 0, 1, 1), (int)CCaptchaGate::ADMIT_ACTIVATED);
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(1, 0, 1, 1), (int)CCaptchaGate::ADMIT_QUEUED);
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(2, 0, 1, 1), (int)CCaptchaGate::ADMIT_FULL);

	Gate.by_utf8xbot_9046(0);
	std::vector<int> vActivated;
	Gate.by_utf8xbot_9051_promote(0, 1, vActivated);
	ASSERT_EQ((int)vActivated.size(), 1);
	EXPECT_EQ(vActivated[0], 1);
	EXPECT_TRUE(Gate.by_utf8xbot_9053_is_active(1));
	EXPECT_EQ(Gate.by_utf8xbot_1927(1), 0);
}

TEST(Captcha, GateRejoiningClientGoesToBackOfQueue)
{
	CCaptchaGate Gate;
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(0, 10, 1, 2), (int)CCaptchaGate::ADMIT_ACTIVATED);
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(2, 20, 1, 2), (int)CCaptchaGate::ADMIT_QUEUED);
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(7, 30, 1, 2), (int)CCaptchaGate::ADMIT_QUEUED);

	// Duplicate admissions must not reset a timer or move a waiting client.
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(0, 40, 1, 2), (int)CCaptchaGate::ADMIT_KNOWN);
	EXPECT_EQ(Gate.by_utf8xbot_9055_start_time(0), 10);
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(2, 40, 1, 2), (int)CCaptchaGate::ADMIT_KNOWN);
	EXPECT_EQ(Gate.by_utf8xbot_1927(2), 1);
	Gate.by_utf8xbot_9046(2);
	EXPECT_EQ(Gate.by_utf8xbot_1927(7), 1);
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(2, 50, 1, 2), (int)CCaptchaGate::ADMIT_QUEUED);
	EXPECT_EQ(Gate.by_utf8xbot_1927(2), 2);

	Gate.by_utf8xbot_9046(0);
	std::vector<int> vActivated;
	Gate.by_utf8xbot_9051_promote(60, 2, vActivated);
	const std::vector<int> vExpected = {7, 2};
	EXPECT_EQ(vActivated, vExpected);
	EXPECT_EQ(Gate.by_utf8xbot_9054_active_count(), 2);
}

TEST(Captcha, GateTimeoutStartsOnPromotion)
{
	CCaptchaGate Gate;
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(0, 10, 2, 1), (int)CCaptchaGate::ADMIT_ACTIVATED);
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(1, 20, 2, 1), (int)CCaptchaGate::ADMIT_ACTIVATED);
	EXPECT_EQ(Gate.by_utf8xbot_9050_admit(2, 20, 2, 1), (int)CCaptchaGate::ADMIT_QUEUED);

	int aTimedOut[3];
	auto CollectTimeouts = [&](int64_t Now) {
		return Gate.by_utf8xbot_9052_collect_timeouts(Now, 10, 2, aTimedOut, std::size(aTimedOut));
	};
	EXPECT_EQ(CollectTimeouts(30), 0);
	ASSERT_EQ(CollectTimeouts(31), 1);
	EXPECT_EQ(aTimedOut[0], 0);
	Gate.by_utf8xbot_9046(aTimedOut[0]);
	std::vector<int> vActivated;
	Gate.by_utf8xbot_9051_promote(31, 2, vActivated);
	EXPECT_EQ(Gate.by_utf8xbot_9055_start_time(2), 31);

	// The promoted client still has time when the second client expires.
	ASSERT_EQ(CollectTimeouts(51), 1);
	EXPECT_EQ(aTimedOut[0], 1);
	Gate.by_utf8xbot_9046(aTimedOut[0]);
	ASSERT_EQ(CollectTimeouts(52), 1);
	EXPECT_EQ(aTimedOut[0], 2);
}
