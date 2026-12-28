package de.smartcaravan.cockpit;

import android.app.job.JobParameters;
import android.app.job.JobService;

/** Die taegliche Pruefung im Hintergrund. */
public class UpdateJob extends JobService {
    @Override
    public boolean onStartJob(JobParameters params) {
        new Thread(() -> {
            try {
                Updates.notifyIfNew(this, Updates.check(this));
            } catch (Exception e) {
                // Kein Internet oder GitHub nicht erreichbar: beim naechsten Lauf wieder.
            }
            jobFinished(params, false);
        }).start();
        return true;
    }

    @Override
    public boolean onStopJob(JobParameters params) {
        return false;
    }
}
