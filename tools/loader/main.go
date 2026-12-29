// IZ2S ADV loader: a tiny local web UI for flashing a Cardputer ADV.
// The browser talks to the ESP32-S3 ROM loader through Web Serial; this
// process only serves the embedded page and firmware files on localhost.
package main

import (
	"crypto/sha256"
	"embed"
	"encoding/hex"
	"encoding/json"
	"flag"
	"fmt"
	"io/fs"
	"log"
	"mime"
	"net"
	"net/http"
	"os"
	"os/exec"
	"runtime"
	"time"
)

const version = "0.7.1"

const (
	defaultPayloadSize    = 0x200000
	partitionTableAddress = 0x8000
	partitionTableSize    = 0x1000
)

//go:embed assets
var embedded embed.FS

type fileMeta struct {
	Size   int    `json:"size"`
	SHA256 string `json:"sha256"`
}

type layoutMeta struct {
	Name                 string `json:"name"`
	PartitionTable       string `json:"partitionTable"`
	PartitionTableSize   int    `json:"partitionTableSize"`
	PartitionTableSHA256 string `json:"partitionTableSHA256"`
	WriteBootloader      bool   `json:"writeBootloader"`
	BootloaderOffset     uint32 `json:"bootloaderOffset"`
	AppOffset            uint32 `json:"appOffset"`
	AppSize              int    `json:"appSize"`
	PayloadOffset        uint32 `json:"payloadOffset"`
	KeysOffset           uint32 `json:"keysOffset"`
}

type layoutsMeta struct {
	M5Launcher layoutMeta `json:"m5launcher"`
	Clean      layoutMeta `json:"clean"`
}

type requirements struct {
	PartitionTableAddress uint32   `json:"partitionTableAddress"`
	PartitionTableSize    int      `json:"partitionTableSize"`
	KeysBlobBytes         int      `json:"keysBlobBytes"`
	KeysVersion           int      `json:"keysVersion"`
	KeysFields            []string `json:"keysFields"`
}

type metadata struct {
	Version      string       `json:"version"`
	Board        string       `json:"board"`
	Chip         string       `json:"chip"`
	App          fileMeta     `json:"app"`
	Payload      fileMeta     `json:"payload"`
	Bootloader   fileMeta     `json:"bootloader"`
	Layouts      layoutsMeta  `json:"layouts"`
	Requirements requirements `json:"requirements"`
}

func sha256Hex(data []byte) string {
	sum := sha256.Sum256(data)
	return hex.EncodeToString(sum[:])
}

func loadFile(name string) ([]byte, error) {
	return fs.ReadFile(embedded, "assets/"+name)
}

func init() {
	_ = mime.AddExtensionType(".mjs", "text/javascript; charset=utf-8")
}

func main() {
	var (
		port      = flag.Int("port", 0, "local HTTP port (0 chooses a free port)")
		listen    = flag.String("listen", "127.0.0.1", "local address to listen on")
		noBrowser = flag.Bool("no-browser", false, "do not open the browser automatically")
	)
	flag.Parse()

	sub, err := fs.Sub(embedded, "assets")
	if err != nil {
		log.Fatal(err)
	}
	firmware, err := loadFile("firmware.bin")
	if err != nil {
		log.Fatal(err)
	}
	payload, err := loadFile("payload.bin")
	if err != nil {
		log.Fatal(err)
	}
	bootloader, err := loadFile("bootloader.bin")
	if err != nil {
		log.Fatal(err)
	}
	partM5, err := loadFile("partition-m5launcher.bin")
	if err != nil {
		log.Fatal(err)
	}
	partClean, err := loadFile("partition-full.bin")
	if err != nil {
		log.Fatal(err)
	}
	if len(firmware) == 0 || len(payload) != defaultPayloadSize ||
		len(bootloader) == 0 || len(partM5) == 0 || len(partClean) == 0 {
		log.Fatal("embedded firmware, payload, bootloader or partition table has an unexpected size")
	}

	meta := metadata{
		Version: version,
		Board:   "M5Stack Cardputer ADV",
		Chip:    "ESP32-S3",
		App: fileMeta{
			Size:   len(firmware),
			SHA256: sha256Hex(firmware),
		},
		Payload: fileMeta{
			Size:   len(payload),
			SHA256: sha256Hex(payload),
		},
		Bootloader: fileMeta{
			Size:   len(bootloader),
			SHA256: sha256Hex(bootloader),
		},
		Layouts: layoutsMeta{
			M5Launcher: layoutMeta{
				Name:                 "M5Launcher preserved",
				PartitionTable:       "/partition-m5launcher.bin",
				PartitionTableSize:   len(partM5),
				PartitionTableSHA256: sha256Hex(partM5),
				WriteBootloader:      false,
				AppOffset:            0x170000,
				AppSize:              0x48F000,
				PayloadOffset:        0x5FF000,
				KeysOffset:           0x7FF000,
			},
			Clean: layoutMeta{
				Name:                 "Clean 8 MiB layout",
				PartitionTable:       "/partition-full.bin",
				PartitionTableSize:   len(partClean),
				PartitionTableSHA256: sha256Hex(partClean),
				WriteBootloader:      true,
				BootloaderOffset:     0,
				AppOffset:            0x10000,
				AppSize:              0x5EF000,
				PayloadOffset:        0x5FF000,
				KeysOffset:           0x7FF000,
			},
		},
		Requirements: requirements{
			PartitionTableAddress: partitionTableAddress,
			PartitionTableSize:    partitionTableSize,
			KeysBlobBytes:         76,
			KeysVersion:           1,
			KeysFields:            []string{"aes_kek_generation_source", "aes_key_generation_source", "master_key_00", "master_key_12"},
		},
	}
	if len(firmware) > meta.Layouts.M5Launcher.AppSize {
		log.Fatal("firmware does not fit the smallest full-install application slot")
	}

	mux := http.NewServeMux()
	mux.Handle("/", http.FileServer(http.FS(sub)))
	mux.HandleFunc("/api/meta", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json; charset=utf-8")
		_ = json.NewEncoder(w).Encode(meta)
	})
	mux.HandleFunc("/api/health", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "text/plain; charset=utf-8")
		_, _ = w.Write([]byte("ok\n"))
	})

	handler := http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Cache-Control", "no-store")
		w.Header().Set("X-Content-Type-Options", "nosniff")
		w.Header().Set("Referrer-Policy", "no-referrer")
		mux.ServeHTTP(w, r)
	})

	address := fmt.Sprintf("%s:%d", *listen, *port)
	listener, err := net.Listen("tcp", address)
	if err != nil {
		log.Fatalf("Cannot listen on %s: %v", address, err)
	}
	url := "http://" + listener.Addr().String() + "/"
	fmt.Printf("IZ2S ADV Loader %s\n", version)
	fmt.Printf("Board: M5Stack Cardputer ADV (ESP32-S3FN8)\n")
	fmt.Printf("Firmware: %d bytes  sha256 %s\n", len(firmware), meta.App.SHA256)
	fmt.Printf("Payload:  %d bytes  sha256 %s\n", len(payload), meta.Payload.SHA256)
	fmt.Printf("Bootloader: %d bytes  sha256 %s\n", len(bootloader), meta.Bootloader.SHA256)
	fmt.Printf("Open: %s\n", url)
	fmt.Println("Keep this window open. Press Ctrl+C to stop the loader.")
	if !*noBrowser {
		go func() {
			time.Sleep(350 * time.Millisecond)
			if err := openBrowser(url); err != nil {
				fmt.Printf("Could not open the browser automatically: %v\n", err)
			}
		}()
	}
	server := &http.Server{
		Handler:           handler,
		ReadHeaderTimeout: 5 * time.Second,
	}
	log.Fatal(server.Serve(listener))
}

func openBrowser(url string) error {
	var cmd *exec.Cmd
	switch runtime.GOOS {
	case "windows":
		cmd = exec.Command("rundll32", "url.dll,FileProtocolHandler", url)
	case "darwin":
		cmd = exec.Command("open", url)
	default:
		cmd = exec.Command("xdg-open", url)
	}
	cmd.Stdout = os.Stdout
	cmd.Stderr = os.Stderr
	return cmd.Start()
}
