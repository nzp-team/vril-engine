/*
Copyright (C) 2026 NZ:P Team

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#include "nzportable_def.h"
#include "crc.h"

#define MAX_SAVE_KEYS 8
#define SAVE_KEY_SIZE 33
#define LOCAL_SAVE_PATH_SIZE (MAX_OSPATH + SAVE_KEY_SIZE - 1 + sizeof("/data/locker/.json.tmp"))
#define SAVE_XOR_MASK 0x6e3bc149u
#define SAVE_VALUE_LIMIT 1000000
#define LOCKER_SAVE_FIELDS 5

static char bank_session_keys[MAX_SAVE_KEYS][SAVE_KEY_SIZE];
static char locker_session_keys[MAX_SAVE_KEYS][SAVE_KEY_SIZE];

typedef struct {
	char key[SAVE_KEY_SIZE];
	qboolean locker;
	int values[LOCKER_SAVE_FIELDS];
	double save_at;
} local_save_t;

static local_save_t local_saves[MAX_SAVE_KEYS * 2];

void CL_ResetLocalSaveSession(void)
{
	memset(bank_session_keys, 0, sizeof(bank_session_keys));
	memset(locker_session_keys, 0, sizeof(locker_session_keys));
}

static qboolean CL_LocalSavePath(char *path, size_t size, qboolean locker, const char *key)
{
	return COM_BuildFilePath(path, size, FS_GetPath(FS_PATH_WRITABLE), va("data/%s/%s.json", locker ? "locker" : "bank", key));
}

static qboolean CL_ReadLocalSave(char *path, char *data, size_t size)
{
	int handle = -1;
	int length = Sys_FileOpenRead(path, &handle);
	if (handle == -1)
		return false;

	qboolean valid = length > 0 && (size_t)length < size && Sys_FileRead(handle, data, length) == length;
	Sys_FileClose(handle);
	if (!valid || memchr(data, 0, length) || memchr(data, '\n', length - 1)) {
		Con_Printf("Could not read local save %s\n", path);
		return false;
	}

	data[length] = 0;
	return true;
}

static unsigned int CL_BankChecksum(const char *key, unsigned int encoded)
{
	const char *data = va("%s:%u", key, encoded);
	return CRC_Block((const unsigned char *)data, strlen(data));
}

static int CL_BankLoad(const char *key)
{
	char path[LOCAL_SAVE_PATH_SIZE], data[128];
	unsigned int encoded, checksum;
	char extra;
	int balance = 0;

	if (!CL_LocalSavePath(path, sizeof(path), false, key))
		return 0;
	if (!CL_ReadLocalSave(path, data, sizeof(data)))
		return 0;

	if (sscanf(data, "{\"version\":1,\"balance\":%u,\"checksum\":%u} %c", &encoded, &checksum, &extra) == 2 &&
		strchr(data, '}') && checksum == CL_BankChecksum(key, encoded) &&
		(encoded ^ SAVE_XOR_MASK) <= SAVE_VALUE_LIMIT) {
		balance = encoded ^ SAVE_XOR_MASK;
	} else {
		Con_Printf("Could not read bank save %s\n", path);
	}
	return balance;
}

static qboolean CL_WriteLocalSave(const char *path, const char *data)
{
	char temp[LOCAL_SAVE_PATH_SIZE];

	int length = snprintf(temp, sizeof(temp), "%s.tmp", path);
	if (length < 0 || (size_t)length >= sizeof(temp))
		return false;

	COM_CreatePath(temp);
	return Sys_WriteFileAtomic(path, temp, data, strlen(data));
}

static qboolean CL_BankSave(const char *key, int balance)
{
	char path[LOCAL_SAVE_PATH_SIZE], data[128];
	unsigned int encoded = (unsigned int)balance ^ SAVE_XOR_MASK;

	if (!CL_LocalSavePath(path, sizeof(path), false, key))
		return false;

	snprintf(data, sizeof(data), "{\"version\":1,\"balance\":%u,\"checksum\":%u}\n",
		encoded, CL_BankChecksum(key, encoded));
	return CL_WriteLocalSave(path, data);
}

static unsigned int CL_LockerChecksum(const char *key, const unsigned int *encoded)
{
	const char *data = va("%s:%u:%u:%u:%u:%u", key, encoded[0], encoded[1], encoded[2], encoded[3], encoded[4]);
	return CRC_Block((const unsigned char *)data, strlen(data));
}

static void CL_LockerLoad(const char *key, int *values)
{
	char path[LOCAL_SAVE_PATH_SIZE], data[192];
	unsigned int encoded[LOCKER_SAVE_FIELDS], checksum;
	int end = 0;

	if (!CL_LocalSavePath(path, sizeof(path), true, key))
		return;
	if (!CL_ReadLocalSave(path, data, sizeof(data)))
		return;

	qboolean valid = sscanf(data, "{\"version\":1,\"weapon\":%u,\"magazine\":%u,\"left\":%u,\"reserve\":%u,\"tier\":%u,\"checksum\":%u} %n",
			&encoded[0], &encoded[1], &encoded[2], &encoded[3], &encoded[4], &checksum, &end) == 6 &&
		end && !data[end] && checksum == CL_LockerChecksum(key, encoded);

	if (valid) {
		for (int i = 0; i < LOCKER_SAVE_FIELDS; i++) {
			encoded[i] ^= SAVE_XOR_MASK;
			if (encoded[i] > SAVE_VALUE_LIMIT)
				valid = false;
		}
	}
	if (!valid) {
		Con_Printf("Could not read locker save %s\n", path);
		return;
	}
	for (int i = 0; i < LOCKER_SAVE_FIELDS; i++)
		values[i] = encoded[i];
}

static qboolean CL_LockerSave(const char *key, const int *values)
{
	char path[LOCAL_SAVE_PATH_SIZE], data[192];
	unsigned int encoded[LOCKER_SAVE_FIELDS];

	if (!CL_LocalSavePath(path, sizeof(path), true, key))
		return false;
	for (int i = 0; i < LOCKER_SAVE_FIELDS; i++)
		encoded[i] = (unsigned int)values[i] ^ SAVE_XOR_MASK;
	snprintf(data, sizeof(data), "{\"version\":1,\"weapon\":%u,\"magazine\":%u,\"left\":%u,\"reserve\":%u,\"tier\":%u,\"checksum\":%u}\n",
		encoded[0], encoded[1], encoded[2], encoded[3], encoded[4], CL_LockerChecksum(key, encoded));
	return CL_WriteLocalSave(path, data);
}

void CL_SavePending(qboolean flush)
{
	double now = Sys_FloatTime();

	for (int i = 0; i < MAX_SAVE_KEYS * 2; i++) {
		local_save_t *save = &local_saves[i];
		if (!save->key[0] || (!flush && save->save_at > now))
			continue;
		qboolean saved = save->locker ?
			CL_LockerSave(save->key, save->values) :
			CL_BankSave(save->key, save->values[0]);
		if (saved) {
			save->key[0] = 0;
		} else {
			Con_Printf("Could not save %s \"%s\"\n", save->locker ? "locker" : "bank", save->key);
			save->save_at = now + 5;
		}
	}
}

static local_save_t *CL_FindPendingSave(qboolean locker, const char *key, local_save_t **free_slot)
{
	*free_slot = NULL;
	for (int i = 0; i < MAX_SAVE_KEYS * 2; i++) {
		local_save_t *save = &local_saves[i];
		if (!save->key[0])
			*free_slot = save;
		else if (save->locker == locker && !strcmp(save->key, key))
			return save;
	}
	return NULL;
}

void CL_ParseLocalSave(qboolean locker)
{
	int index = MSG_ReadByte();
	int values[LOCKER_SAVE_FIELDS] = {0};
	values[0] = MSG_ReadLong();
	if (locker) {
		for (int i = 1; i < LOCKER_SAVE_FIELDS; i++)
			values[i] = MSG_ReadLong();
	}
	const char *key = MSG_ReadString();
	size_t length = strlen(key);

	if (cls.demoplayback || msg_badread || index < 0 || index >= MAX_SAVE_KEYS ||
		!length || length >= SAVE_KEY_SIZE || strspn(key, "abcdefghijklmnopqrstuvwxyz0123456789_-") != length)
		return;
	if (values[0] < -1 || values[0] > SAVE_VALUE_LIMIT)
		return;
	for (int i = 1; i < LOCKER_SAVE_FIELDS; i++)
		if (values[i] < 0 || values[i] > SAVE_VALUE_LIMIT)
			return;

	local_save_t *free_slot;
	local_save_t *pending = CL_FindPendingSave(locker, key, &free_slot);

	char *session_key = locker ? locker_session_keys[index] : bank_session_keys[index];
	if (values[0] == -1) {
		if (session_key[0])
			return;
		Q_strncpyz(session_key, (char *)key, SAVE_KEY_SIZE);
		if (pending)
			memcpy(values, pending->values, sizeof(values));
		else {
			memset(values, 0, sizeof(values));
			if (locker)
				CL_LockerLoad(key, values);
			else
				values[0] = CL_BankLoad(key);
		}
		MSG_WriteByte(&cls.message, clc_stringcmd);
		if (locker)
			MSG_WriteString(&cls.message, va("locker_weapon %d %d %d %d %d %d",
				index, values[0], values[1], values[2], values[3], values[4]));
		else
			MSG_WriteString(&cls.message, va("bank_balance %d %d", index, values[0]));
		return;
	}

	if (strcmp(session_key, key))
		return;

	if (!pending && !free_slot) {
		CL_SavePending(true);
		pending = CL_FindPendingSave(locker, key, &free_slot);
	}
	if (!pending)
		pending = free_slot;
	if (!pending) {
		Con_Printf("Pending local saves are full\n");
		return;
	}

	Q_strncpyz(pending->key, (char *)key, SAVE_KEY_SIZE);
	pending->locker = locker;
	memcpy(pending->values, values, sizeof(values));
	pending->save_at = Sys_FloatTime() + 2;
}
