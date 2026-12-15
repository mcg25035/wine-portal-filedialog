/* Exercises the file dialogs against mock_portal.py. Compare the output with expected.txt. */
#define COBJMACROS
#include <windows.h>
#include <shobjidl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
static int okcalls, reject, typechanges, timerticks;
static HRESULT WINAPI qi(IFileDialogEvents*i,REFIID r,void**o){*o=i;return S_OK;}
static ULONG WINAPI ar(IFileDialogEvents*i){return 2;}
static HRESULT WINAPI ok(IFileDialogEvents*i,IFileDialog*d){IShellItem*s;HRESULT h=IFileDialog_GetResult(d,&s);okcalls++;if(SUCCEEDED(h))IShellItem_Release(s);return okcalls<=reject?S_FALSE:S_OK;}
static HRESULT WINAPI fcg(IFileDialogEvents*i,IFileDialog*d,IShellItem*s){return S_OK;}
static HRESULT WINAPI e(IFileDialogEvents*i,IFileDialog*d){return S_OK;}
static HRESULT WINAPI tc(IFileDialogEvents*i,IFileDialog*d){typechanges++;return S_OK;}
static HRESULT WINAPI sv(IFileDialogEvents*i,IFileDialog*d,IShellItem*s,FDE_SHAREVIOLATION_RESPONSE*r){return E_NOTIMPL;}
static HRESULT WINAPI ow(IFileDialogEvents*i,IFileDialog*d,IShellItem*s,FDE_OVERWRITE_RESPONSE*r){printf("  OnOverwrite\n");*r=FDEOR_ACCEPT;return S_OK;}
static IFileDialogEventsVtbl vt={qi,ar,ar,ok,fcg,e,e,sv,tc,ow};
static IFileDialogEvents ev={&vt};
static void CALLBACK tick(HWND h,UINT m,UINT_PTR i,DWORD t){timerticks++;}
static void pw(const WCHAR*w){char b[2000];WideCharToMultiByte(CP_UTF8,0,w,-1,b,2000,0,0);printf("%s",b);}
static void run(const char*t,int save,const WCHAR*name,int rej,int idx,DWORD opt){
 IFileDialog*d;IShellItem*s;IFileDialogCustomize*c;DWORD ck;UINT fi=99;WCHAR*w;HRESULT h;
 COMDLG_FILTERSPEC f[]={{L"Wave",L"*.wav;*.wave"},{L"FLAC",L"*.flac"},{L"專案/FLP",L"*.flp"},{L"All",L"*.*"}};
 okcalls=typechanges=timerticks=0;reject=rej;
 h=CoCreateInstance(save?&CLSID_FileSaveDialog:&CLSID_FileOpenDialog,0,CLSCTX_INPROC_SERVER,save?&IID_IFileSaveDialog:&IID_IFileOpenDialog,(void**)&d); if(FAILED(h)){printf("CoCreate %08lx\n",h);exit(1);}
 IFileDialog_SetOptions(d,opt|FOS_OVERWRITEPROMPT);IFileDialog_SetFileTypes(d,4,f);IFileDialog_SetFileTypeIndex(d,idx);
 if(name)IFileDialog_SetFileName(d,name);{char tt[64];WCHAR tw[64];sprintf(tt,"T:%s",t);MultiByteToWideChar(CP_ACP,0,tt,-1,tw,64);IFileDialog_SetTitle(d,tw);}
 IFileDialog_Advise(d,&ev,&ck);
 IFileDialog_QueryInterface(d,&IID_IFileDialogCustomize,(void**)&c);IFileDialogCustomize_AddMenu(c,5,L"Favorites");IFileDialogCustomize_Release(c);
 h=IFileDialog_Show(d,0);IFileDialog_GetFileTypeIndex(d,&fi);
 printf("%s: hr=%08lx type=%u ok=%d typechange=%d %s",t,h,fi,okcalls,typechanges,strcmp(t,"slow")?"":timerticks>=20?"responsive":"BLOCKED");
 if(h==S_OK&&!(opt&FOS_ALLOWMULTISELECT)&&SUCCEEDED(IFileDialog_GetResult(d,&s))){IShellItem_GetDisplayName(s,SIGDN_FILESYSPATH,&w);printf(" path=");pw(w);IShellItem_Release(s);IFileDialog_GetFileName(d,&w);printf(" name=");pw(w);}
 if(h==S_OK&&(opt&FOS_ALLOWMULTISELECT)){IShellItemArray*a;DWORD n=0;IFileOpenDialog_GetResults((IFileOpenDialog*)d,&a);IShellItemArray_GetCount(a,&n);printf(" count=%lu",n);}
 printf("\n");fflush(stdout);IFileDialog_Release(d);}
int main(void){char b[4096]="";BOOL r;OPENFILENAMEA o={sizeof(o)};
 CoInitialize(0);SetTimer(0,0,50,tick);
 run("save",1,L"song",0,2,0);run("switch",1,L"song.wav",0,1,0);run("addext",1,L"x",0,2,0);run("exists",1,L"x",0,2,0);
 run("chinese",1,L"歌曲.flp",0,3,0);run("cancel",1,L"a.flac",0,2,0);run("reject",1,L"a.flac",1,2,0);run("slow",1,L"a.flac",0,2,0);
 run("open",0,0,0,3,0);run("multi",0,0,0,4,FOS_ALLOWMULTISELECT);
 o.lpstrFile=b;o.nMaxFile=sizeof(b);o.lpstrFilter="Wave\0*.wav\0Flac\0*.flac\0";o.nFilterIndex=1;o.lpstrDefExt="wav";o.lpstrTitle="T:legacysave";o.Flags=OFN_EXPLORER;
 r=GetSaveFileNameA(&o);printf("legacysave: %d %s off=%d ext=%d idx=%lu\n",r,b,o.nFileOffset,o.nFileExtension,o.nFilterIndex);
 b[0]=0;o.lpstrTitle="T:legacymulti";o.Flags=OFN_EXPLORER|OFN_ALLOWMULTISELECT;r=GetOpenFileNameA(&o);printf("legacymulti: %d",r);{char*p=b;while(*p){printf(" [%s]",p);p+=strlen(p)+1;}}printf(" off=%d\n",o.nFileOffset);
 return 0;}
