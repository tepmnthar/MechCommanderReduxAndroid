package org.mechcommander.redux;

import android.app.Activity;
import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.ListView;
import android.widget.TextView;

import java.io.File;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** Redux opens native filesystem paths directly, including for writes in the game directory. */
public final class FolderPickerActivity extends Activity {
    private final LinkedHashMap<File, String> volumes = new LinkedHashMap<>();
    private final ExecutorService scanner = Executors.newSingleThreadExecutor();
    private final List<File> entries = new ArrayList<>();
    private ArrayAdapter<String> adapter;
    private File folder;
    private int generation;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN |
                View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        setContentView(R.layout.folder_picker);
        StorageManager manager = getSystemService(StorageManager.class);
        if (Build.VERSION.SDK_INT >= 30) {
            for (StorageVolume volume : manager.getStorageVolumes()) {
                File root = volume.getDirectory();
                if (root != null) volumes.put(root, volume.getDescription(this));
            }
        } else {
            for (File files : getExternalFilesDirs(null)) {
                if (files == null) continue;
                StorageVolume volume = manager.getStorageVolume(files);
                // getExternalFilesDirs(null) ends in Android/data/<package>/files.
                File root = files;
                for (int i = 0; i < 4; ++i) root = root.getParentFile();
                if (volume != null && root != null) volumes.put(root, volume.getDescription(this));
            }
        }
        File primary = Environment.getExternalStorageDirectory();
        if (!volumes.containsKey(primary)) volumes.put(primary, primary.getPath());
        adapter = new ArrayAdapter<>(this, R.layout.folder_name);
        ListView list = findViewById(R.id.folders);
        list.setAdapter(adapter);
        list.setOnItemClickListener((parent, view, position, id) -> browse(entries.get(position)));
        findViewById(R.id.up_folder).setOnClickListener(v -> up());
        findViewById(R.id.cancel_folder).setOnClickListener(v -> finish());
        findViewById(R.id.use_folder).setOnClickListener(v -> {
            if (folder == null) return;
            setResult(RESULT_OK, new Intent().putExtra("folder", folder.getAbsolutePath()));
            finish();
        });
        String initial = state == null ? PortSettings.preferences(this).getString(PortSettings.GAME_ROOT, primary.getPath())
                : state.getString("folder");
        browse(initial == null ? null : new File(initial));
    }

    @Override protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putString("folder", folder == null ? null : folder.getPath());
    }

    private void up() {
        if (folder != null) browse(volumes.containsKey(folder) ? null : folder.getParentFile());
    }

    private void browse(File next) {
        folder = next;
        int request = ++generation;
        entries.clear();
        adapter.clear();
        TextView path = findViewById(R.id.folder_path);
        TextView hint = findViewById(R.id.marker_hint);
        findViewById(R.id.up_folder).setEnabled(next != null);
        findViewById(R.id.use_folder).setEnabled(next != null);
        if (next == null) {
            path.setText(R.string.storage_volumes);
            hint.setText("");
            entries.addAll(volumes.keySet());
            adapter.addAll(volumes.values());
            return;
        }
        path.setText(next.getAbsolutePath());
        hint.setText(R.string.reading_folder);
        scanner.execute(() -> {
            File[] files = next.listFiles();
            List<File> directories = new ArrayList<>();
            boolean found = false;
            if (files != null) {
                for (File child : files) {
                    if (child.isDirectory()) directories.add(child);
                    else if (child.getName().equalsIgnoreCase("MCX.EXE") && child.isFile()) found = true;
                }
            }
            directories.sort((a, b) -> a.getName().compareToIgnoreCase(b.getName()));
            int message = files == null ? R.string.cannot_list_folder :
                    found ? R.string.marker_found : R.string.marker_missing;
            runOnUiThread(() -> {
                if (generation != request) return;
                entries.addAll(directories);
                List<String> names = new ArrayList<>(directories.size());
                for (File file : directories) names.add(file.getName());
                adapter.addAll(names);
                hint.setText(message);
            });
        });
    }

    @Override protected void onDestroy() {
        ++generation;
        scanner.shutdownNow();
        super.onDestroy();
    }
}
