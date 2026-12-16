#include "captcha_session.h"

#include <base/fs.h>
#include <base/secure.h>

#include <cerrno>
#include <deque>
#include <string_view>
#include <unordered_map>
#include <utility>

CCaptchaSession::CCaptchaSession()
{
	m_aCode[0] = 0;
	m_CodeLen = 0;

	m_ActiveClient = -1;
	m_StartTime = 0;
	m_TypedChars = 0;
	m_Attempts = 0;
	m_LastAttempt = 0;
}

void CCaptchaSession::by_utf8xbot_A(int NumDigits)
{
	if(NumDigits < 1)
		NumDigits = 1;
	if(NumDigits > 15)
		NumDigits = 15;
	for(int i = 0; i < NumDigits; i++)
	{
		unsigned char Rnd = 0;
		secure_random_fill(&Rnd, sizeof(Rnd));
		m_aCode[i] = (char)('0' + (Rnd % 10));
	}
	m_aCode[NumDigits] = 0;
	m_CodeLen = NumDigits;
}

const char *CCaptchaSession::by_utf8xbot_B() const
{
	return m_aCode;
}

int CCaptchaSession::by_utf8xbot_C(int Digit) const
{
	if(Digit < 0 || Digit >= m_CodeLen)
		return -1;
	return m_aCode[Digit] - '0';
}

void CCaptchaSession::by_utf8xbot_D(int Client, int64_t Now)
{
	m_ActiveClient = Client;
	m_StartTime = Now;
	m_TypedChars = 0;
	m_Attempts = 0;
	m_LastAttempt = 0;
}

void CCaptchaSession::by_utf8xbot_E()
{
	m_ActiveClient = -1;
}

int CCaptchaSession::by_utf8xbot_F() const
{
	return m_ActiveClient;
}

bool CCaptchaSession::by_utf8xbot_M(int64_t Now, int64_t Freq)
{
	if(Freq > 0 && m_LastAttempt != 0 && (Now - m_LastAttempt) < (Freq / 2))
		return false;
	m_LastAttempt = Now;
	m_Attempts++;
	if(m_Attempts > 20)
		return false;
	return true;
}

bool CCaptchaSession::by_utf8xbot_G(int64_t Now, int64_t Freq, int TimeoutSec) const
{
	return (Now - m_StartTime) > (Freq * (int64_t)TimeoutSec);
}

bool CCaptchaSession::by_utf8xbot_H(const char *pAnswer) const
{
	if(!pAnswer)
		return false;
	const char *pStart = pAnswer;
	while(*pStart == ' ' || *pStart == '\t')
		pStart++;
	int Len = (int)strlen(pStart);
	while(Len > 0 && (pStart[Len - 1] == ' ' || pStart[Len - 1] == '\t' || pStart[Len - 1] == '\r' || pStart[Len - 1] == '\n'))
		Len--;
	char aTrimmed[16];
	if(Len < 0)
		Len = 0;
	if(Len > 15)
		return false;
	for(int i = 0; i < Len; i++)
		aTrimmed[i] = pStart[i];
	aTrimmed[Len] = 0;
	if(Len != m_CodeLen)
		return false;
	return strcmp(aTrimmed, m_aCode) == 0;
}

const char *CCaptchaSession::by_utf8xbot_I()
{
	return "Введи цифры из лазеров в чат что бы пройти капчу";
}

int CCaptchaSession::by_utf8xbot_J(int64_t Now, int64_t Freq)
{
	const char *pPhrase = by_utf8xbot_I();
	int Len = (int)strlen(pPhrase);
	if(Freq <= 0)
		return Len;
	int64_t ElapsedMs = ((Now - m_StartTime) * (int64_t)1000) / Freq;
	if(ElapsedMs < 0)
		ElapsedMs = 0;
	int64_t Shown = ElapsedMs / 50;
	if(Shown > (int64_t)Len)
		Shown = Len;
	m_TypedChars = (int)Shown;
	return (int)Shown;
}

namespace
{
	struct SWlEntry
	{
		std::string m_Ip;
		int64_t m_Ts;
	};

	std::unordered_map<std::string, int64_t> s_Whitelist;
	std::string s_LoadedPath;
	bool s_Loaded = false;
	int64_t s_LastCheck = 0;

	bool IsExpired(int64_t Timestamp, int64_t NowUnix, int TtlSec)
	{
		return TtlSec > 0 && Timestamp < NowUnix && (uint64_t)NowUnix - (uint64_t)Timestamp > (uint64_t)TtlSec;
	}

	template<typename F>
	bool ReadWhitelistEntries(const char *pPath, F OnEntry)
	{
		FILE *pFile = fopen(pPath, "r");
		if(!pFile)
			return errno == ENOENT;
		char aLine[256];
		while(fgets(aLine, sizeof(aLine), pFile))
		{
			int Len = (int)strlen(aLine);
			while(Len > 0 && (aLine[Len - 1] == '\n' || aLine[Len - 1] == '\r' || aLine[Len - 1] == ' ' || aLine[Len - 1] == '\t'))
				aLine[--Len] = 0;
			if(Len <= 0)
				continue;
			char *pSpace = strchr(aLine, ' ');
			SWlEntry Entry;
			if(pSpace)
			{
				*pSpace = 0;
				Entry.m_Ip = aLine;
				Entry.m_Ts = (int64_t)strtoll(pSpace + 1, nullptr, 10);
			}
			else
			{
				Entry.m_Ip = aLine;
				Entry.m_Ts = 0;
			}
			if(!Entry.m_Ip.empty())
				OnEntry(std::move(Entry));
		}
		const bool Ok = !ferror(pFile);
		return fclose(pFile) == 0 && Ok;
	}
}

void CCaptchaSession::WriteWhitelist(const char *pPath, const char *pIp, int64_t NowUnix, int MaxEntries, int TtlSec)
{
	if(pIp)
		(void)WriteWhitelistBatch(pPath, {pIp}, NowUnix, MaxEntries, TtlSec);
}

bool CCaptchaSession::WriteWhitelistBatch(const char *pPath, const std::vector<std::string> &vIps, int64_t NowUnix, int MaxEntries, int TtlSec)
{
	if(!pPath || !*pPath)
		return false;
	if(vIps.empty())
		return true;

	// Repeated admissions refresh an address and move it to the end of the file.
	std::unordered_map<std::string_view, size_t> LastIndex;
	for(size_t i = 0; i < vIps.size(); i++)
	{
		const std::string &Ip = vIps[i];
		if(Ip.empty() || Ip.find_first_of(" \t\r\n") != std::string::npos || Ip.find('\0') != std::string::npos)
			return false;
		LastIndex[Ip] = i;
	}

	// Bound memory even when the file predates a reduction of the configured cap.
	std::deque<SWlEntry> vKept;
	auto Keep = [&](SWlEntry &&Entry) {
		if(MaxEntries > 0 && vKept.size() >= (size_t)MaxEntries)
			vKept.pop_front();
		vKept.push_back(std::move(Entry));
	};
	const bool ReadOk = ReadWhitelistEntries(pPath, [&](SWlEntry &&Entry) {
		if(!LastIndex.contains(Entry.m_Ip) && !IsExpired(Entry.m_Ts, NowUnix, TtlSec))
			Keep(std::move(Entry));
	});
	if(!ReadOk)
		return false;
	for(size_t i = 0; i < vIps.size(); i++)
	{
		if(LastIndex.at(vIps[i]) == i)
			Keep({vIps[i], NowUnix});
	}

	std::string TempPath = std::string(pPath) + ".tmp";
	FILE *pFile = fopen(TempPath.c_str(), "w");
	if(!pFile)
		return false;
	bool Ok = true;
	for(const SWlEntry &E : vKept)
	{
		if(fprintf(pFile, "%s %lld\n", E.m_Ip.c_str(), (long long)E.m_Ts) < 0)
		{
			Ok = false;
			break;
		}
	}
	if(fclose(pFile) != 0)
		Ok = false;
	if(!Ok || fs_rename(TempPath.c_str(), pPath) != 0)
	{
		(void)fs_remove(TempPath.c_str());
		return false;
	}

	if(s_Loaded && s_LoadedPath == pPath)
	{
		s_Whitelist.clear();
		for(SWlEntry &Entry : vKept)
			s_Whitelist[std::move(Entry.m_Ip)] = Entry.m_Ts;
		s_LastCheck = NowUnix;
	}
	return true;
}

bool CCaptchaSession::IsWhitelisted(const char *pPath, const char *pIp, int64_t NowUnix, int TtlSec)
{
	if(!pPath || !pIp)
		return false;

	if(!s_Loaded || s_LoadedPath != pPath || NowUnix > s_LastCheck)
	{
		s_LastCheck = NowUnix;
		s_Whitelist.clear();
		const bool ReadOk = ReadWhitelistEntries(pPath, [](SWlEntry &&Entry) {
			s_Whitelist[std::move(Entry.m_Ip)] = Entry.m_Ts;
		});
		if(!ReadOk)
			s_Whitelist.clear();
		s_LoadedPath = pPath;
		s_Loaded = true;
	}

	auto It = s_Whitelist.find(std::string(pIp));
	if(It == s_Whitelist.end())
		return false;
	if(It->second > NowUnix)
		return false;
	if(IsExpired(It->second, NowUnix, TtlSec))
		return false;
	return true;
}

int CCaptchaSession::GatePacket(const char *pPath, const char *pIp, int64_t NowUnix, int TtlSec, int64_t Now, int64_t Freq, int64_t *pGraceSince)
{
	if(IsWhitelisted(pPath, pIp, NowUnix, TtlSec))
	{
		if(pGraceSince)
			*pGraceSince = 0;
		return GATE_PASS;
	}
	if(!pGraceSince)
		return GATE_DROP;
	if(*pGraceSince == 0)
	{
		*pGraceSince = Now;
		return GATE_DROP;
	}
	if(Now - *pGraceSince > Freq * 3)
	{
		*pGraceSince = 0;
		return GATE_KICK;
	}
	return GATE_DROP;
}
