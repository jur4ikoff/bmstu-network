// Measure completed HTTP GET requests over separate TCP connections.
package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"net/http"
	"os"
	"sync"
	"time"
)

func main() {
	url := flag.String("url", "", "URL to request")
	connections := flag.Int("connections", 1, "Maximum concurrent requests")
	requests := flag.Int("requests", 12000, "Total requests in the run")
	size := flag.Int64("bytes", 4096, "Expected response body size")
	flag.Parse()
	if *url == "" || *connections < 1 || *requests < *connections || *size < 0 {
		fmt.Fprintln(os.Stderr, "expected a URL and positive counts, with requests >= connections")
		os.Exit(2)
	}

	client := &http.Client{
		Transport: &http.Transport{DisableKeepAlives: true},
		Timeout:   3 * time.Second,
	}
	start := make(chan struct{})
	failures := make([]int, *connections)
	var workers sync.WaitGroup
	for index := range failures {
		workers.Add(1)
		go func(index int) {
			defer workers.Done()
			<-start
			for request := index; request < *requests; request += *connections {
				response, err := client.Get(*url)
				if err != nil {
					failures[index]++
					continue
				}
				count, err := io.Copy(io.Discard, response.Body)
				response.Body.Close()
				if err != nil || response.StatusCode != http.StatusOK || count != *size {
					failures[index]++
				}
			}
		}(index)
	}
	started := time.Now()
	close(start)
	workers.Wait()
	elapsed := time.Since(started).Seconds()
	failed := 0
	for _, count := range failures {
		failed += count
	}
	result := struct {
		Completed int     `json:"completed"`
		Failed    int     `json:"failed"`
		Seconds   float64 `json:"seconds"`
	}{*requests - failed, failed, elapsed}
	if err := json.NewEncoder(os.Stdout).Encode(result); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
