package updatecheck

import (
	"encoding/json"
	"maps"
	"os"
	"path/filepath"
	"slices"
	"testing"
	"time"
)

// cases reads the shared vectors in spec/update-check/vectors.
func cases[T any](t *testing.T, file string) []T {
	t.Helper()
	raw, err := os.ReadFile(filepath.Join("..", "..", "spec", "update-check", "vectors", file))
	if err != nil {
		t.Fatal(err)
	}
	var root struct{ Cases []T }
	if err := json.Unmarshal(raw, &root); err != nil {
		t.Fatalf("%s: %v", file, err)
	}
	if len(root.Cases) == 0 {
		t.Fatalf("%s has no cases", file)
	}
	return root.Cases
}

type vectorState struct {
	Enabled        bool       `json:"enabled"`
	LastCheck      *time.Time `json:"last_check"`
	SkippedVersion *string    `json:"skipped_version"`
}

func (v vectorState) state() State {
	s := State{Enabled: v.Enabled}
	if v.LastCheck != nil {
		s.LastCheck = *v.LastCheck
	}
	if v.SkippedVersion != nil {
		s.SkippedVersion = *v.SkippedVersion
	}
	return s
}

func trigger(t *testing.T, s string) Trigger {
	t.Helper()
	switch s {
	case "auto":
		return Automatic
	case "manual":
		return Manual
	}
	t.Fatalf("trigger %q", s)
	return 0
}

func TestCompareVectors(t *testing.T) {
	type vector struct {
		Name, A, B string
		Expected   *int
	}
	for _, c := range cases[vector](t, "compare.json") {
		t.Run(c.Name, func(t *testing.T) {
			got, ok := CompareVersions(c.A, c.B)
			if ok != (c.Expected != nil) {
				t.Fatalf("CompareVersions(%q, %q) ok = %v", c.A, c.B, ok)
			}
			if ok && got != *c.Expected {
				t.Errorf("CompareVersions(%q, %q) = %d, want %d", c.A, c.B, got, *c.Expected)
			}
		})
	}
}

func TestManifestVectors(t *testing.T) {
	type vector struct {
		Name, Raw, Version, URL, Notes string
		Valid                          bool
		AssetKeys                      []string `json:"asset_keys"`
	}
	for _, c := range cases[vector](t, "manifest.json") {
		t.Run(c.Name, func(t *testing.T) {
			m, err := ParseManifest([]byte(c.Raw))
			if !c.Valid {
				if err == nil {
					t.Fatal("the manifest should be refused")
				}
				return
			}
			if err != nil {
				t.Fatal(err)
			}
			if m.Version != c.Version || m.URL != c.URL || m.Notes != c.Notes {
				t.Errorf("got %q %q %q, want %q %q %q", m.Version, m.URL, m.Notes, c.Version, c.URL, c.Notes)
			}
			if keys := slices.Sorted(maps.Keys(m.Assets)); !slices.Equal(keys, c.AssetKeys) {
				t.Errorf("asset keys %q, want %q", keys, c.AssetKeys)
			}
		})
	}
}

func TestAssetVectors(t *testing.T) {
	type vector struct {
		Name, OS, Arch string
		Assets         json.RawMessage
		Expected       *string
	}
	for _, c := range cases[vector](t, "asset.json") {
		t.Run(c.Name, func(t *testing.T) {
			m, err := ParseManifest([]byte(`{"schema":1,"version":"1.0.0","url":"https://e.com/r","assets":` +
				string(c.Assets) + `}`))
			if err != nil {
				t.Fatal(err)
			}
			checkAsset(t, FindAsset(m, Platform{c.OS, c.Arch}), c.Expected)
		})
	}
}

func checkAsset(t *testing.T, got *Asset, want *string) {
	t.Helper()
	switch {
	case got == nil && want != nil:
		t.Errorf("no asset, want %q", *want)
	case got != nil && want == nil:
		t.Errorf("asset %q, want none", got.Key)
	case got != nil && got.Key != *want:
		t.Errorf("asset %q, want %q", got.Key, *want)
	}
}

func TestDueVectors(t *testing.T) {
	type vector struct {
		Name, Trigger string
		State         vectorState
		Now           time.Time
		Expected      bool
	}
	for _, c := range cases[vector](t, "due.json") {
		t.Run(c.Name, func(t *testing.T) {
			if got := IsDue(c.State.state(), c.Now, trigger(t, c.Trigger)); got != c.Expected {
				t.Errorf("IsDue = %v, want %v", got, c.Expected)
			}
		})
	}
}

func TestEvaluateVectors(t *testing.T) {
	type vector struct {
		Name, Current, Trigger, OS, Arch string
		Manifest                         json.RawMessage
		State                            vectorState
		Expected                         *struct {
			Version, URL string
			AssetKey     *string `json:"asset_key"`
		}
	}
	for _, c := range cases[vector](t, "evaluate.json") {
		t.Run(c.Name, func(t *testing.T) {
			m, err := ParseManifest(c.Manifest)
			if err != nil {
				t.Fatal(err)
			}
			got := Evaluate(m, c.Current, c.State.state(), trigger(t, c.Trigger), Platform{c.OS, c.Arch})
			if (got != nil) != (c.Expected != nil) {
				t.Fatalf("Evaluate = %+v, want %+v", got, c.Expected)
			}
			if got == nil {
				return
			}
			if got.Version != c.Expected.Version || got.URL != c.Expected.URL {
				t.Errorf("got %q %q, want %q %q", got.Version, got.URL, c.Expected.Version, c.Expected.URL)
			}
			checkAsset(t, got.Asset, c.Expected.AssetKey)
		})
	}
}
