package vn.thanh.pad;

import android.app.Activity;
import android.bluetooth.*;
import android.bluetooth.le.*;
import android.content.Intent;
import android.os.*;
import android.webkit.*;
import android.net.Uri;
import java.util.*;
import android.util.Base64;
import org.json.JSONObject;

public class Main extends Activity {
    private WebView view;
    private ValueCallback<Uri[]> picker;
    private BluetoothGatt link;
    private BluetoothGattCharacteristic rx;
    private BluetoothLeScanner scanner;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final UUID service = uuid(0);
    private static UUID uuid(int n) {
        return UUID.fromString("baf0000"+n+"-cade-4f01-9000-112233445566");
    }
    @Override public void onCreate(Bundle b) {
        super.onCreate(b);
        view=new WebView(this);
        view.getSettings().setJavaScriptEnabled(true);
        view.getSettings().setAllowFileAccess(false);
        view.getSettings().setAllowContentAccess(false);
        view.setWebViewClient(new WebViewClient(){
            public boolean shouldOverrideUrlLoading(WebView v,WebResourceRequest r){return true;}
        });
        view.setWebChromeClient(new WebChromeClient(){
            public boolean onShowFileChooser(WebView v,ValueCallback<Uri[]> callback,FileChooserParams params){
                if(picker!=null)picker.onReceiveValue(null);
                picker=callback;
                Intent intent=new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE);
                intent.setType(params.getAcceptTypes().length>0 && "image/*".equals(params.getAcceptTypes()[0])?"image/*":"*/*");
                startActivityForResult(intent,42);
                return true;
            }
        });
        view.addJavascriptInterface(new Bridge(),"AndroidPad");
        setContentView(view);
        view.loadUrl("file:///android_asset/index.html");
    }
    @Override protected void onActivityResult(int req,int result,Intent data){
        super.onActivityResult(req,result,data);
        if(req==42 && picker!=null){
            picker.onReceiveValue(result==RESULT_OK && data!=null?new Uri[]{data.getData()}:null);
            picker=null;
        }
    }
    private void emit(String type,String value){
        view.evaluateJavascript("window.padEvent("+JSONObject.quote(type)+","+JSONObject.quote(value)+")",null);
    }
    private void stopScan(){
        if(scanner!=null){scanner.stopScan(scan);scanner=null;}
    }
    private void close(){
        main.removeCallbacks(timeout);
        stopScan();
        if(link!=null){link.close();link=null;}
        rx=null;
    }
    private void fail(String msg){close();emit("error",msg);}
    private final Runnable timeout=()->fail("Hết thời gian. Kiểm tra Bluetooth, ghép đôi và vị trí trên Android cũ.");
    private final ScanCallback scan=new ScanCallback(){
        public void onScanFailed(int code){fail("Lỗi quét "+code);}
        public void onScanResult(int t,ScanResult result){
            if(scanner==null)return;
            stopScan();
            link=result.getDevice().connectGatt(Main.this,false,callbacks,BluetoothDevice.TRANSPORT_LE);
            if(link==null)fail("Không mở được GATT");
        }
    };
    private BluetoothDevice paired(){
        if(Build.VERSION.SDK_INT>=31 && checkSelfPermission("android.permission.BLUETOOTH_CONNECT")!=0)return null;
        BluetoothAdapter adapter=getSystemService(BluetoothManager.class).getAdapter();
        if(adapter==null || !adapter.isEnabled())return null;
        BluetoothDevice found=null;
        for(BluetoothDevice device:adapter.getBondedDevices()){
            if(!"ThanhPad".equals(device.getName()))continue;
            if(found!=null)return null;
            found=device;
        }
        return found;
    }
    private void start(){
        BluetoothDevice known=paired();
        if(known!=null){
            close();
            main.postDelayed(timeout,60000);
            link=known.connectGatt(this,false,callbacks,BluetoothDevice.TRANSPORT_LE);
            if(link==null)fail("Không mở được GATT");
            return;
        }
        String[] perms=Build.VERSION.SDK_INT>=31?
            new String[]{"android.permission.BLUETOOTH_SCAN","android.permission.BLUETOOTH_CONNECT"}:
            new String[]{"android.permission.ACCESS_FINE_LOCATION"};
        for(String perm:perms)if(checkSelfPermission(perm)!=0){requestPermissions(perms,1);return;}
        close();
        BluetoothAdapter adapter=getSystemService(BluetoothManager.class).getAdapter();
        if(adapter==null || !adapter.isEnabled()){fail("Hãy bật Bluetooth");return;}
        scanner=adapter.getBluetoothLeScanner();
        if(scanner==null){fail("Không thể quét BLE");return;}
        main.postDelayed(timeout,60000);
        scanner.startScan(Collections.singletonList(new ScanFilter.Builder().setServiceUuid(new ParcelUuid(service)).build()),
            new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(),scan);
    }
    @Override public void onRequestPermissionsResult(int req,String[] names,int[] results){
        if(results.length==0){fail("Chưa cấp quyền");return;}
        for(int i:results)if(i!=0){fail("Cần quyền quét và kết nối BLE");return;}
        start();
    }
    private final BluetoothGattCallback callbacks=new BluetoothGattCallback(){
        public void onConnectionStateChange(BluetoothGatt g,int status,int state){
            main.post(()->{
                if(g!=link)return;
                if(status!=0 || state==BluetoothProfile.STATE_DISCONNECTED){fail("Ngắt BLE "+status);return;}
                if(state==BluetoothProfile.STATE_CONNECTED && !g.requestMtu(247))g.discoverServices();
            });
        }
        public void onMtuChanged(BluetoothGatt g,int mtu,int status){
            main.post(()->{if(g==link){emit("mtu",""+(status==0?mtu:23));g.discoverServices();}});
        }
        public void onServicesDiscovered(BluetoothGatt g,int status){
            main.post(()->{
                if(g!=link)return;
                BluetoothGattService s=g.getService(service);
                if(s==null || status!=0){fail("Thiếu dịch vụ ThanhPad");return;}
                rx=s.getCharacteristic(uuid(1));
                BluetoothGattCharacteristic tx=s.getCharacteristic(uuid(2));
                if(rx==null || tx==null || !g.setCharacteristicNotification(tx,true)){fail("Thiếu kênh BLE");return;}
                BluetoothGattDescriptor d=tx.getDescriptor(UUID.fromString("00002902-0000-1000-8000-00805f9b34fb"));
                if(d==null || !d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE) || !g.writeDescriptor(d))fail("Không đăng ký được sự kiện");
            });
        }
        public void onDescriptorWrite(BluetoothGatt g,BluetoothGattDescriptor d,int status){
            main.post(()->{if(g==link){
                if(status!=0){fail("Ghép đôi chưa xong, kết nối lại sau khi nhập mã. Mã lỗi "+status);return;}
                android.util.Log.i("ThanhPad","Notifications enabled");
                main.removeCallbacks(timeout);emit("ready","");
            }});
        }
        public void onCharacteristicWrite(BluetoothGatt g,BluetoothGattCharacteristic c,int status){
            main.post(()->{if(g==link){if(status!=0)fail("Lỗi ghi "+status);else emit("written","");}});
        }
        public void onCharacteristicChanged(BluetoothGatt g,BluetoothGattCharacteristic c){
            byte[] packet=c.getValue();
            if(packet.length==9 && (packet[1]&255)==132)
                android.util.Log.d("ThanhPad","Encoder "+Arrays.toString(packet));
            if(packet.length>=2)android.util.Log.d("ThanhPad","RX type "+(packet[1]&255));
            String data=Base64.encodeToString(packet,Base64.NO_WRAP);
            main.post(()->{if(g==link)emit("data",data);});
        }
    };
    public class Bridge {
        @JavascriptInterface public boolean hasPairedPad(){return paired()!=null;}
        @JavascriptInterface public void connect(){main.post(()->start());}
        @JavascriptInterface public void disconnect(){main.post(()->close());}
        @JavascriptInterface public void write(String data){
            main.post(()->{
                if(link==null || rx==null || data.length()>328){fail("Chưa kết nối");return;}
                rx.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
                rx.setValue(Base64.decode(data,Base64.DEFAULT));
                if(!link.writeCharacteristic(rx))fail("GATT đang bận");
            });
        }
    }
    @Override protected void onDestroy(){close();view.destroy();super.onDestroy();}
}
