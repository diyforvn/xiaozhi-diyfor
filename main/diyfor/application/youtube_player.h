#ifndef YOUTUBE_PLAYER_H
#define YOUTUBE_PLAYER_H

// ============================================================================
// YoutubePlayer
// Luong nghe nhac tren YouTube, TACH RIENG voi MusicPlayer (nhac GitHub).
// Lay MP3 tu add-on "YouTube MP3 Service" (yt_mp3) tren Home Assistant, roi
// phat bang cung engine MediaLibrary (chung bo giai ma/loa, nen tai mot thoi
// diem chi phat duoc 1 bai: bat ky luong nao).
//
// MCP tool: self.youtube.play / self.youtube.control / self.youtube.set_server
// ============================================================================

class YoutubePlayer {
public:
    static YoutubePlayer& GetInstance();

    void Initialize();

private:
    YoutubePlayer() = default;
    YoutubePlayer(const YoutubePlayer&) = delete;
    YoutubePlayer& operator=(const YoutubePlayer&) = delete;

    void RegisterMcpTools();
};

#endif  // YOUTUBE_PLAYER_H
