/* Where the game writes on the PS5: caches and swap file (cache/), logs/, bug-reports/, radv-shader-cache/, saves (user/),
   language.txt and longshot_options.ini. An installed package (/app0) is read-only, and saves here survive uninstalling the
   game. Folders are made 0777 so FTP can replace or delete files. Other platforms keep using the game folder (hos_data_path_a,
   data_folder_path). Plain C, for both. */
#pragma once
#define HOS_DATA_DIR "/data/PPSA93339"
