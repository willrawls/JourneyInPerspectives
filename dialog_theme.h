#pragma once
#include <dwmapi.h>
#include <commctrl.h>
#include <uxtheme.h>
#pragma comment(lib,"gdi32.lib")
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"comctl32.lib")
#pragma comment(lib,"uxtheme.lib")

namespace Panels {
constexpr COLORREF background=RGB(11,20,34),field=RGB(18,36,58),text=RGB(233,244,255),
                   accent=RGB(103,222,241),button=RGB(35,64,90);
inline HBRUSH color(HDC dc,COLORREF value){
    SetDCBrushColor(dc,value);
    return static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
}
inline LRESULT CALLBACK paintButton(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        RECT r;GetClientRect(h,&r);
        DWORD style=GetWindowLong(h,GWL_STYLE)&BS_TYPEMASK;
        bool check=style==BS_AUTOCHECKBOX;
        bool focus=GetFocus()==h;
        bool down=(SendMessage(h,BM_GETSTATE,0,0)&BST_PUSHED)!=0;
        bool main=style==BS_DEFPUSHBUTTON;
        FillRect(dc,&r,color(dc,check?background:down?RGB(49,89,119):main?RGB(18,99,119):button));
        if(focus)FrameRect(dc,&r,color(dc,accent));
        if(check){
            int box=int(min(16L,r.bottom-3));
            RECT mark{2,(r.bottom-box)/2,2+box,(r.bottom+box)/2};
            FrameRect(dc,&mark,color(dc,accent));
            if(SendMessage(h,BM_GETCHECK,0,0)==BST_CHECKED){
                InflateRect(&mark,-3,-3);FillRect(dc,&mark,color(dc,accent));
            }
            r.left=box+9;
        }
        wchar_t title[512]{};
        GetWindowText(h,title,512);
        auto font=SelectObject(dc,reinterpret_cast<HFONT>(SendMessage(h,WM_GETFONT,0,0)));
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,IsWindowEnabled(h)?text:RGB(135,155,174));
        DrawText(dc,title,-1,&r,DT_VCENTER|DT_SINGLELINE|(check?DT_LEFT:DT_CENTER));
        SelectObject(dc,font);EndPaint(h,&ps);return 0;
    }
    auto result=DefSubclassProc(h,msg,wp,lp);
    if(msg==BM_SETCHECK||msg==BM_SETSTATE||msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_ENABLE||msg==WM_SETTEXT)
        InvalidateRect(h,nullptr,FALSE);
    return result;
}
inline BOOL CALLBACK prepare(HWND h,LPARAM){
    wchar_t type[64]{};
    GetClassName(h,type,64);
    if(!_wcsicmp(type,L"Button")){
        SetWindowTheme(h,L"",L"");
        SetWindowSubclass(h,paintButton,1,0);
    }
    return TRUE;
}
inline INT_PTR theme(HWND h,UINT msg,WPARAM wp){
    if(msg==WM_INITDIALOG){
        BOOL dark=TRUE;
        DwmSetWindowAttribute(h,20,&dark,sizeof(dark));
        EnumChildWindows(h,prepare,0);
    }
    if(msg==WM_CTLCOLORDLG||msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX||msg==WM_CTLCOLORBTN){
        HDC dc=reinterpret_cast<HDC>(wp);
        auto bg=msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX?field:background;
        SetTextColor(dc,text);SetBkColor(dc,bg);
        return reinterpret_cast<INT_PTR>(color(dc,bg));
    }
    return 0;
}

struct Notice {LPCWSTR message,title;UINT flags;};
inline INT_PTR CALLBACK notice(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(auto result=theme(h,msg,wp))return result;
    if(msg==WM_INITDIALOG){
        auto& n=*reinterpret_cast<Notice*>(lp);
        SetWindowText(h,n.title);SetDlgItemText(h,1201,n.message);
        if((n.flags&MB_TYPEMASK)==MB_YESNO){
            SetDlgItemText(h,IDOK,L"Yes");SetDlgItemText(h,IDCANCEL,L"No");
        }else if((n.flags&MB_TYPEMASK)==MB_OK)ShowWindow(GetDlgItem(h,IDCANCEL),SW_HIDE);
        if(n.flags&MB_DEFBUTTON2){
            SendMessage(h,DM_SETDEFID,IDCANCEL,0);
            SetFocus(GetDlgItem(h,IDCANCEL));return FALSE;
        }
        return TRUE;
    }
    if(msg==WM_COMMAND&&(LOWORD(wp)==IDOK||LOWORD(wp)==IDCANCEL)){
        EndDialog(h,LOWORD(wp));return TRUE;
    }
    return FALSE;
}
inline int notify(HWND owner,LPCWSTR message,LPCWSTR title,UINT flags){
    Notice info{message,title,flags};
    auto r=DialogBoxParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(106),owner,notice,LPARAM(&info));
    if(r==-1)return MessageBox(owner,message,title,flags);
    if((flags&MB_TYPEMASK)==MB_YESNO)return r==IDOK?IDYES:IDNO;
    return int(r);
}
}
