/* Exercises the file dialogs against mock_portal.py. Compare the output with expected.txt. */
#define COBJMACROS
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define IDC_PORTAL_AGAIN 0x5f1
static int okcalls, reject, typechanges, timerticks;
static HRESULT WINAPI qi(IFileDialogEvents*i,REFIID r,void**o){*o=i;return S_OK;}
static ULONG WINAPI ar(IFileDialogEvents*i){return 2;}
static HRESULT WINAPI ok(IFileDialogEvents*i,IFileDialog*d){IShellItem*s;HRESULT h=IFileDialog_GetResult(d,&s);okcalls++;if(SUCCEEDED(h))IShellItem_Release(s);return okcalls<=reject?S_FALSE:S_OK;}
static HRESULT WINAPI fcg(IFileDialogEvents*i,IFileDialog*d,IShellItem*s){return S_OK;}
static HRESULT WINAPI e(IFileDialogEvents*i,IFileDialog*d){return S_OK;}
static HRESULT WINAPI tc(IFileDialogEvents*i,IFileDialog*d){typechanges++;return S_OK;}
static HRESULT WINAPI sv(IFileDialogEvents*i,IFileDialog*d,IShellItem*s,FDE_SHAREVIOLATION_RESPONSE*r){return E_NOTIMPL;}
static HRESULT WINAPI ow(IFileDialogEvents*i,IFileDialog*d,IShellItem*s,FDE_OVERWRITE_RESPONSE*r){printf("  OnOverwrite\n");*r=FDEOR_ACCEPT;return S_OK;}
/* like FL Studio: remembers the folder for its favorites menu */
static int folderchanges,selchanges;static char lastfolder[512];
static HRESULT WINAPI fc(IFileDialogEvents*i,IFileDialog*d){IShellItem*s;WCHAR*w;folderchanges++;if(SUCCEEDED(IFileDialog_GetFolder(d,&s))){if(SUCCEEDED(IShellItem_GetDisplayName(s,SIGDN_FILESYSPATH,&w))){WideCharToMultiByte(CP_UTF8,0,w,-1,lastfolder,512,0,0);CoTaskMemFree(w);}IShellItem_Release(s);}return S_OK;}
static HRESULT WINAPI sc(IFileDialogEvents*i,IFileDialog*d){selchanges++;return S_OK;}
static IFileDialogEventsVtbl vt={qi,ar,ar,ok,fcg,fc,sc,sv,tc,ow};
static IFileDialogEvents ev={&vt};
static void CALLBACK tick(HWND h,UINT m,UINT_PTR i,DWORD t){timerticks++;}
static void pw(const WCHAR*w){char b[2000];WideCharToMultiByte(CP_UTF8,0,w,-1,b,2000,0,0);printf("%s",b);}

/* Plays the user in our custom dialog: "choose again" again_n times, a favorites menu that calls
 * SetFolder() fav_n times, then OK. Answers Yes to overwrite questions. */
static IFileDialog*volatile curdlg;static volatile int again_n,fav_n,customs,prompts;
static BOOL CALLBACK drive(HWND w,LPARAM l){DWORD pid;char cls[16];
 GetWindowThreadProcessId(w,&pid);if(pid!=GetCurrentProcessId()||!IsWindowVisible(w)||!IsWindowEnabled(w))return TRUE;
 GetClassNameA(w,cls,16);if(strcmp(cls,"#32770"))return TRUE;
 if(GetDlgItem(w,IDC_PORTAL_AGAIN)){customs++;
  if(again_n){again_n--;PostMessageA(w,WM_COMMAND,IDC_PORTAL_AGAIN,0);}
  else if(fav_n&&curdlg){IShellItem*s;fav_n--;if(SUCCEEDED(SHCreateItemFromParsingName(L"C:\\海底譚",0,&IID_IShellItem,(void**)&s))){IFileDialog_SetFolder(curdlg,s);IShellItem_Release(s);}}
  else PostMessageA(w,WM_COMMAND,IDOK,0);
  *(int*)l=1;return FALSE;}
 if(GetDlgItem(w,IDYES)){prompts++;PostMessageA(w,WM_COMMAND,IDYES,0);*(int*)l=1;return FALSE;}
 return TRUE;}
static DWORD WINAPI driver(void*p){CoInitialize(0);for(;;){int acted=0;EnumWindows(drive,(LPARAM)&acted);Sleep(acted?700:50);}}

static void run(const char*t,int save,const WCHAR*name,int rej,int idx,DWORD opt,int menu){
 IFileDialog*d;IShellItem*s;IFileDialogCustomize*c;DWORD ck;UINT fi=99;WCHAR*w;HRESULT h;
 COMDLG_FILTERSPEC f[]={{L"Wave",L"*.wav;*.wave"},{L"FLAC",L"*.flac"},{L"專案/FLP",L"*.flp"},{L"All",L"*.*"}};
 okcalls=typechanges=timerticks=customs=folderchanges=selchanges=0;lastfolder[0]=0;reject=rej;
 h=CoCreateInstance(save?&CLSID_FileSaveDialog:&CLSID_FileOpenDialog,0,CLSCTX_INPROC_SERVER,save?&IID_IFileSaveDialog:&IID_IFileOpenDialog,(void**)&d); if(FAILED(h)){printf("CoCreate %08lx\n",h);exit(1);}
 IFileDialog_SetOptions(d,opt|FOS_OVERWRITEPROMPT);IFileDialog_SetFileTypes(d,4,f);IFileDialog_SetFileTypeIndex(d,idx);
 if(name)IFileDialog_SetFileName(d,name);{char tt[64];WCHAR tw[64];sprintf(tt,"T:%s",t);MultiByteToWideChar(CP_ACP,0,tt,-1,tw,64);IFileDialog_SetTitle(d,tw);}
 IFileDialog_Advise(d,&ev,&ck);
 if(menu){IFileDialog_QueryInterface(d,&IID_IFileDialogCustomize,(void**)&c);IFileDialogCustomize_AddMenu(c,5,L"Favorites");IFileDialogCustomize_Release(c);}
 curdlg=d;h=IFileDialog_Show(d,0);curdlg=0;IFileDialog_GetFileTypeIndex(d,&fi);
 printf("%s: hr=%08lx type=%u ok=%d typechange=%d custom=%d folderchange=%d [%s] selchange=%d %s",t,h,fi,okcalls,typechanges,customs,folderchanges,lastfolder,selchanges,strcmp(t,"slow")?"":timerticks>=20?"responsive":"BLOCKED");
 if(h==S_OK&&!(opt&FOS_ALLOWMULTISELECT)&&SUCCEEDED(IFileDialog_GetResult(d,&s))){IShellItem_GetDisplayName(s,SIGDN_FILESYSPATH,&w);printf(" path=");pw(w);IShellItem_Release(s);IFileDialog_GetFileName(d,&w);printf(" name=");pw(w);}
 if(h==S_OK&&(opt&FOS_ALLOWMULTISELECT)){IShellItemArray*a;DWORD n=0;IFileOpenDialog_GetResults((IFileOpenDialog*)d,&a);IShellItemArray_GetCount(a,&n);printf(" count=%lu",n);}
 printf("\n");fflush(stdout);IFileDialog_Release(d);}

static char seq[64],spec[512],folder[512];static int wide,ctrl,visible,okn,rejectok;
static UINT_PTR CALLBACK hook(HWND h,UINT m,WPARAM w,LPARAM l){HWND p=GetParent(h);
 if(m==WM_INITDIALOG&&ctrl)CreateWindowA("BUTTON","Extra",WS_CHILD|WS_VISIBLE,0,0,50,20,h,(HMENU)1234,0,0);
 if(m==WM_NOTIFY){UINT c=((NMHDR*)l)->code;char k=c==CDN_INITDONE?'I':c==CDN_FOLDERCHANGE?'F':c==CDN_SELCHANGE?'S':c==CDN_TYPECHANGE?'T':c==CDN_FILEOK?'O':0;size_t n=strlen(seq);
  if(k&&n<60){seq[n]=k;seq[n+1]=0;}
  if(c==CDN_SELCHANGE||c==CDN_FILEOK){if(wide){WCHAR b[512];SendMessageW(p,CDM_GETSPEC,512,(LPARAM)b);WideCharToMultiByte(CP_UTF8,0,b,-1,spec,512,0,0);SendMessageW(p,CDM_GETFOLDERPATH,512,(LPARAM)b);WideCharToMultiByte(CP_UTF8,0,b,-1,folder,512,0,0);}
   else{SendMessageA(p,CDM_GETSPEC,512,(LPARAM)spec);SendMessageA(p,CDM_GETFOLDERPATH,512,(LPARAM)folder);}}
  if(c==CDN_FILEOK){visible=IsWindowVisible(p);if(++okn<=rejectok){SetWindowLongPtrA(h,DWLP_MSGRESULT,1);return 1;}}}
 return 0;}
/* a template with a check box, no hook */
static struct{DLGTEMPLATE t;WORD menu,cls,title;DLGITEMTEMPLATE i;WORD c1,c2;WCHAR text[6];WORD extra;}__attribute__((aligned(4))) tmpl={
 {WS_CHILD|WS_VISIBLE|DS_CONTROL|DS_3DLOOK,0,1,0,0,200,20},0,0,0,{WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,0,5,5,100,12,1000},0xffff,0x0080,L"Extra",0};
static int showreadonly;
static void hookrun(const char*t,int save,DWORD fl,int rej){char b[4096]="";OPENFILENAMEA o={sizeof(o)};BOOL r;
 seq[0]=spec[0]=folder[0]=0;okn=visible=prompts=customs=0;rejectok=rej;wide=0;
 o.lpstrFile=b;o.nMaxFile=sizeof(b);o.lpstrFilter="Wave\0*.wav\0Flac\0*.flac\0";o.nFilterIndex=1;o.lpstrDefExt="wav";o.lpstrTitle=t;o.Flags=OFN_EXPLORER|OFN_ENABLEHOOK|OFN_HIDEREADONLY|fl;o.lpfnHook=hook;
 if(fl&OFN_ENABLETEMPLATEHANDLE){o.Flags&=~OFN_ENABLEHOOK;o.lpfnHook=0;o.hInstance=(HINSTANCE)&tmpl;}
 if(showreadonly)o.Flags&=~OFN_HIDEREADONLY;
 r=save?GetSaveFileNameA(&o):GetOpenFileNameA(&o);
 printf("%s: %d %s seq=%s spec=[%s] folder=[%s] idx=%lu ok=%d prompts=%d custom=%d%s\n",t+2,r,b,seq,spec,folder,o.nFilterIndex,okn,prompts,customs,o.lpfnHook&&okn?(visible?" visible":" hidden"):"");fflush(stdout);}
static void hookmulti(void){WCHAR b[4096]=L"";OPENFILENAMEW o={sizeof(o)};BOOL r;WCHAR*p;
 seq[0]=spec[0]=folder[0]=0;okn=0;rejectok=0;wide=1;customs=0;
 o.lpstrFile=b;o.nMaxFile=4096;o.lpstrFilter=L"All\0*.*\0";o.lpstrTitle=L"T:hookmulti";o.Flags=OFN_EXPLORER|OFN_ENABLEHOOK|OFN_HIDEREADONLY|OFN_ALLOWMULTISELECT|OFN_FILEMUSTEXIST;o.lpfnHook=hook;
 r=GetOpenFileNameW(&o);printf("hookmulti: %d",r);for(p=b;*p;p+=lstrlenW(p)+1){printf(" [");pw(p);printf("]");}printf(" seq=%s spec=[%s] folder=[%s] custom=%d\n",seq,spec,folder,customs);fflush(stdout);}

int main(void){char b[4096]="";BOOL r;OPENFILENAMEA o={sizeof(o)};
 CoInitialize(0);SetTimer(0,0,50,tick);CreateDirectoryW(L"C:\\海底譚",0);CreateThread(0,0,driver,0,0,0);
 run("save",1,L"song",0,2,0,1);run("switch",1,L"song.wav",0,1,0,1);run("addext",1,L"x",0,2,0,1);run("exists",1,L"x",0,2,0,1);
 run("chinese",1,L"歌曲.flp",0,3,0,1);run("cancel",1,L"a.flac",0,2,0,1);run("reject",1,L"a.flac",1,2,0,1);run("slow",1,L"a.flac",0,2,0,1);
 run("open",0,0,0,3,0,1);run("multi",0,0,0,4,FOS_ALLOWMULTISELECT,1);
 run("plain",1,L"x",0,2,0,0);run("plainreject",1,L"a.flac",1,2,0,0);
 again_n=1;run("again",1,L"x",0,2,0,1);fav_n=1;run("fav",1,L"x",0,2,0,1);
 o.lpstrFile=b;o.nMaxFile=sizeof(b);o.lpstrFilter="Wave\0*.wav\0Flac\0*.flac\0";o.nFilterIndex=1;o.lpstrDefExt="wav";o.lpstrTitle="T:legacysave";o.Flags=OFN_EXPLORER;
 r=GetSaveFileNameA(&o);printf("legacysave: %d %s off=%d ext=%d idx=%lu\n",r,b,o.nFileOffset,o.nFileExtension,o.nFilterIndex);
 b[0]=0;o.lpstrTitle="T:legacymulti";o.Flags=OFN_EXPLORER|OFN_ALLOWMULTISELECT;r=GetOpenFileNameA(&o);printf("legacymulti: %d",r);{char*p=b;while(*p){printf(" [%s]",p);p+=strlen(p)+1;}}printf(" off=%d\n",o.nFileOffset);
 hookrun("T:hooksave",1,OFN_OVERWRITEPROMPT,0);hookrun("T:hookexists",1,OFN_OVERWRITEPROMPT,0);hookrun("T:hookaddext",1,OFN_OVERWRITEPROMPT,0);
 hookmulti();hookrun("T:hookreject",0,OFN_FILEMUSTEXIST,1);hookrun("T:hookcancel",0,0,0);
 ctrl=1;hookrun("T:hookctrl",0,0,0);hookrun("T:hookctrlreject",0,0,1);ctrl=0;
 showreadonly=1;hookrun("T:hookreadonly",0,0,0);showreadonly=0;
 again_n=1;hookrun("T:tmpl",1,OFN_ENABLETEMPLATEHANDLE|OFN_OVERWRITEPROMPT,0);
 return 0;}
