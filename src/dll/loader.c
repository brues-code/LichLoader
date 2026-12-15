#include <windows.h>
#include <shlwapi.h>

#include "macros.h"

#include "loader.h"
#include "textfile.h"

static void AppendArg(LPWSTR pArg, PWF_DLL_LIST_PARSE_DATA pOutput) {
	int argsBufSize = (pOutput->nAdditionalDLLs + 1) * sizeof(LPWSTR);
	pOutput->pAdditionalDLLs = realloc(pOutput->pAdditionalDLLs, argsBufSize);
	pOutput->pAdditionalDLLs[pOutput->nAdditionalDLLs++] = pArg;
}

// Normalize a path relative to pBase
static LPWSTR NormalizePath(LPCWSTR pBase, LPCWSTR pPath) {
	LPWSTR pAbsolutePath = calloc(MAX_PATH, sizeof(WCHAR));
	// If the path is relative, assume the file exists in pBase (and NOT the current directory)
	if(PathIsRelative(pPath)) {
		PathCombine(pAbsolutePath, pBase, pPath);
	}
	else {
		wcscpy(pAbsolutePath, pPath);
	}

	// Normalize path separators
	for(int i = 0; i < MAX_PATH && pAbsolutePath[i]; i++) {
		if(pAbsolutePath[i] == L'/') {
			pAbsolutePath[i] = L'\\';
		}
	}

	// Remove navigation elements such as "." and ".."
	LPWSTR pCanonicalizedPath = calloc(MAX_PATH, sizeof(WCHAR));
	PathCanonicalize(pCanonicalizedPath, pAbsolutePath);
	free(pAbsolutePath);

	return pCanonicalizedPath;
}

void LoaderParseConfig(LPCWSTR pModulePath, LPCWSTR pConfigPath, PWF_DLL_LIST_PARSE_DATA pOutput) {
	// No config file is fine — there's just nothing to inject
	if(GetFileAttributes(pConfigPath) == INVALID_FILE_ATTRIBUTES) {
		return;
	}

	int nLines = 0;
	LPWSTR* pLines = FromTextFile(pConfigPath, &nLines, TRUE);
	if(!pLines) {
		return;
	}

	for(int i = 0; i < nLines; i++) {
		LPWSTR pNormalizedPath = NormalizePath(pModulePath, pLines[i]);
		free(pLines[i]);

		DWORD attribs = GetFileAttributes(pNormalizedPath);
		// Skip silently if the path does not resolve to a real file — this lets
		// users keep entries for optional/disabled mods in lichloader.txt
		if(attribs == INVALID_FILE_ATTRIBUTES || attribs & FILE_ATTRIBUTE_DIRECTORY) {
			free(pNormalizedPath);
		}
		else {
			AppendArg(pNormalizedPath, pOutput);
		}
	}

	free(pLines);
}
