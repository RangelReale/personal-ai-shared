package updatecheck

import (
	"context"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"time"
)

// The defaults of Options.
const (
	DefaultTimeout = 15 * time.Second
	DefaultMaxSize = 1 << 20
)

// Options is what a check needs to know about the app.
type Options struct {
	// AppName is for the User-Agent, "<AppName>/<CurrentVersion>".
	AppName string
	// CurrentVersion is the running version.
	CurrentVersion string
	// ManifestURL is usually ManifestURL(owner, repo). Tests may use a local
	// server or a file:// URL.
	ManifestURL string
	// Timeout bounds the whole request, redirects included. Zero means
	// DefaultTimeout.
	Timeout time.Duration
	// MaxSize is the largest manifest accepted, in bytes. Zero means
	// DefaultMaxSize.
	MaxSize int64
	// Platform picks the download. Zero means CurrentPlatform.
	Platform Platform
	// Client sends the request. Nil means http.DefaultClient. An Android app
	// built without cgo needs one of its own, because Go finds no DNS server
	// there.
	Client *http.Client
	// Now is the clock, for tests. Nil means time.Now.
	Now func() time.Time
}

// Outcome is how a check ended.
type Outcome int

const (
	// NotDue means that nothing was fetched: the last check is recent, or
	// automatic checks are off.
	NotDue Outcome = iota
	// Failed means that no manifest was read. Result.Err has the reason.
	Failed
	// UpToDate means that there is nothing newer, or that the user skipped it.
	UpToDate
	// UpdateAvailable means that Result.Update is set.
	UpdateAvailable
)

// Result is a check's outcome, and the state to keep.
type Result struct {
	Outcome Outcome
	// Update is set for UpdateAvailable.
	Update *Update
	// Err is set for Failed. Log it; an automatic check never shows it.
	Err error
	// State is the state to keep: LastCheck changes once a manifest is read.
	State State
}

// Check runs a check now. It blocks while it fetches.
func Check(ctx context.Context, o Options, s State, t Trigger) Result {
	now := time.Now
	if o.Now != nil {
		now = o.Now
	}
	at := now()
	if !IsDue(s, at, t) {
		return Result{Outcome: NotDue, State: s}
	}
	raw, err := fetch(ctx, o)
	if err != nil {
		return Result{Outcome: Failed, Err: fmt.Errorf("fetch the update manifest: %w", err), State: s}
	}
	m, err := ParseManifest(raw)
	if err != nil {
		return Result{Outcome: Failed, Err: err, State: s}
	}
	p := o.Platform
	if p == (Platform{}) {
		p = CurrentPlatform()
	}
	update := Evaluate(m, o.CurrentVersion, s, t, p)
	s.LastCheck = at.UTC()
	if update == nil {
		return Result{Outcome: UpToDate, State: s}
	}
	return Result{Outcome: UpdateAvailable, Update: update, State: s}
}

var errTooLarge = errors.New("the manifest is too large")

func fetch(ctx context.Context, o Options) ([]byte, error) {
	maxSize := o.MaxSize
	if maxSize <= 0 {
		maxSize = DefaultMaxSize
	}
	if u, err := url.Parse(o.ManifestURL); err == nil && u.Scheme == "file" {
		path := u.Path
		// file:///C:/x on Windows names C:/x.
		if len(path) > 2 && path[0] == '/' && path[2] == ':' {
			path = path[1:]
		}
		f, err := os.Open(path)
		if err != nil {
			return nil, err
		}
		defer f.Close()
		return readUpTo(f, maxSize)
	}

	timeout := o.Timeout
	if timeout <= 0 {
		timeout = DefaultTimeout
	}
	ctx, cancel := context.WithTimeout(ctx, timeout)
	defer cancel()
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, o.ManifestURL, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("User-Agent", o.AppName+"/"+o.CurrentVersion)
	client := o.Client
	if client == nil {
		client = http.DefaultClient
	}
	resp, err := client.Do(req)
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()
	if resp.StatusCode < 200 || resp.StatusCode > 299 {
		return nil, fmt.Errorf("HTTP status %s", resp.Status)
	}
	return readUpTo(resp.Body, maxSize)
}

func readUpTo(r io.Reader, maxSize int64) ([]byte, error) {
	raw, err := io.ReadAll(io.LimitReader(r, maxSize+1))
	if err != nil {
		return nil, err
	}
	if int64(len(raw)) > maxSize {
		return nil, errTooLarge
	}
	return raw, nil
}
