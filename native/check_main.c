#include "netfx48.h"
#include <stdio.h>
#include <string.h>

static void Widen(const char *source, WCHAR *target, int cch)
{
    MultiByteToWideChar(CP_ACP, 0, source, -1, target, cch);
    target[cch - 1] = L'\0';
}

static int Fetch(const char *key, const char *arch, const char *output)
{
    PackageInfo package;
    WCHAR archW[16];
    WCHAR outputW[MAX_PATH];
    WCHAR error[512];
    WCHAR tempDir[MAX_PATH];
    long long minimum;

    Widen(arch, archW, 16);
    CatalogGet(key, archW, &package);
    if (package.fileName[0] == L'\0')
    {
        printf("unknown package key: %s\n", key);
        return 2;
    }

    if (output != NULL && output[0] != '\0')
    {
        Widen(output, outputW, MAX_PATH);
    }
    else
    {
        GetTempPathW(MAX_PATH, tempDir);
        lstrcatW(tempDir, L"netfx-fetch");
        lstrcatW(tempDir, L"\\");
        lstrcatW(tempDir, package.fileName);
        CopyW(outputW, MAX_PATH, tempDir);
    }

    minimum = CatalogMinSize(package.key, archW);
    printf("fetch %s -> %ls (min %lld bytes)\n", key, outputW, minimum);
    if (!DownloadFile(package.url, outputW, minimum, NULL, NULL, error, 512))
    {
        printf("download failed: %ls\n", error);
        return 1;
    }

    printf("downloaded ok\n");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--fetch") == 0)
        return Fetch(argv[2], argv[3], argc >= 5 ? argv[4] : NULL);

    return RunCheck(TRUE, TRUE) == 0 ? 0 : 1;
}
