"""Fake org.freedesktop.portal.FileChooser that answers without showing any window.

The dialog title (T:<case>) selects the answer."""
import dbus,dbus.service,sys,urllib.parse,os,time
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib
DBusGMainLoop(set_as_default=True); bus=dbus.SessionBus(); bn=dbus.service.BusName('org.freedesktop.portal.Desktop',bus)
D=sys.argv[1]; n={}
class P(dbus.service.Object):
    def go(s,t,o,sender,save):
        t=str(t).removeprefix('T:'); n[t]=n.get(t,0)+1
        fl=o.get('filters',[]); names=[str(f[0]) for f in fl]
        folder=bytes(o['current_folder']).decode().rstrip('\x00') if 'current_folder' in o else None
        print('MOCK',t,'names',names,'cur',str(o['current_filter'][0]) if 'current_filter' in o else None,'name',o.get('current_name'),'folder',folder,flush=True)
        pick=lambda x:[f for f in fl if str(f[0])==x][0]
        u={'save':['song.flac'],'switch':['song.wav'],'addext':['new'],'exists':['exists'],'chinese':['歌 曲%.flp'],'reject':['a.flac'],'slow':['a.flac'],'open':['exists.flac'],'multi':['exists.flac','two.flp'],'legacysave':['leg'],'legacymulti':['exists.flac','two.flp'],'hooksave':['leg'],'hookexists':['exists.flac'],'hookaddext':['exists'],'hookmulti':['exists.flac','two.flp'],'hookreject':['exists.flac'],'plain':['song.flac'],'plainreject':['a.flac'],'hookctrl':['exists.flac'],'hookctrlreject':['exists.flac'],'hookreadonly':['exists.flac']}.get(t,[])
        # answers that change: the second time, after "choose again" or a favorites menu
        if t in ('again','tmpl'): u=[('first.flac' if t=='again' else 'leg') if n[t]==1 else ('second.flac' if t=='again' else 'exists.flac')]
        if t=='fav': u=['first.flac' if n[t]==1 else os.path.basename(folder or '')+'.flac']
        f={'switch':'FLAC','chinese':'專案/FLP','legacysave':'Flac','hooksave':'Flac','hookaddext':'Flac'}.get(t,names[0])
        h='/org/freedesktop/portal/desktop/request/%s/%s'%(sender[1:].replace('.','_'),o['handle_token'])
        r=dbus.Dictionary({'uris':dbus.Array(['file://'+urllib.parse.quote(D+'/'+x) for x in u],signature='s'),'current_filter':pick(f)},signature='sv')
        def emit():
            m=dbus.lowlevel.SignalMessage(h,'org.freedesktop.portal.Request','Response'); m.set_destination(sender)
            m.append(dbus.UInt32(1 if t in ('cancel','hookcancel') else 0),r,signature='ua{sv}'); bus.send_message(m)
        # 'save': answer before the method returns, to check for the race
        emit() if t=='save' else GLib.timeout_add(3000 if t=='slow' else 300,lambda:emit())
        return dbus.ObjectPath(h)
    @dbus.service.method('org.freedesktop.portal.FileChooser',in_signature='ssa{sv}',out_signature='o',sender_keyword='s')
    def SaveFile(self,p,t,o,s=None): return self.go(t,o,s,1)
    @dbus.service.method('org.freedesktop.portal.FileChooser',in_signature='ssa{sv}',out_signature='o',sender_keyword='s')
    def OpenFile(self,p,t,o,s=None): return self.go(t,o,s,0)
P(bus,'/org/freedesktop/portal/desktop'); GLib.MainLoop().run()
