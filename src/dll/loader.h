#pragma once

#include <windows.h>

typedef struct {
	// Absolute paths of the consumer DLLs to load, in lichloader.txt order
	LPWSTR *pAdditionalDLLs;
	// Number of entries in pAdditionalDLLs
	int nAdditionalDLLs;
} WF_DLL_LIST_PARSE_DATA, *PWF_DLL_LIST_PARSE_DATA;

// Parse lichloader.txt into a list, excluding any DLLs that are not found in the game directory
void LoaderParseConfig(LPCWSTR pModulePath, LPCWSTR pConfigPath, PWF_DLL_LIST_PARSE_DATA pOutput);
