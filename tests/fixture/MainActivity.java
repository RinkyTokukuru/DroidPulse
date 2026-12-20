package dev.apklab.fixture;
import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;
public class MainActivity extends Activity {
    private int count=0;
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(48,120,48,48);
        TextView title = new TextView(this);
        title.setText("DroidPulse Demo");
        title.setTextSize(28);
        root.addView(title);
        EditText input = new EditText(this);
        input.setHint("Проверка клавиатуры");
        root.addView(input);
        Button ping = new Button(this);
        ping.setText("Запись в журнал");
        ping.setOnClickListener(v -> {
            Log.i("LabDemo", "Manual event "+(++count));
            title.setText("Событие "+count);
        });
        root.addView(ping);
        Button crash = new Button(this);
        crash.setText("Тестовый вылет");
        crash.setOnClickListener(v -> { throw new IllegalStateException("Lab demo crash"); });
        root.addView(crash);
        setContentView(root);
        Log.i("LabDemo","DroidPulse fixture started");
    }
}
