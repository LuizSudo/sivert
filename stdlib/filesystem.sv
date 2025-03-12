// Sivert Standard Library - Filesystem Module
import core::*
import io::*

struct Path {
    inner: string
}

impl Path {
    function new(s: string) -> Path {
        Path { inner: s }
    }
    
    function exists(&self) -> bool {
        @intrinsic("fs_exists")
    }
    
    function is_file(&self) -> bool {
        @intrinsic("fs_is_file")
    }
    
    function is_dir(&self) -> bool {
        @intrinsic("fs_is_dir")
    }
    
    function join(&self, other: string) -> Path {
        Path::new(self.inner + "/" + other)
    }
    
    function parent(&self) -> Option<Path> {
        @intrinsic("fs_parent")
    }
    
    function file_name(&self) -> Option<string> {
        @intrinsic("fs_file_name")
    }
}

function create_dir(path: &Path) -> IOResult<void> {
    @intrinsic("fs_create_dir")
}

function create_dir_all(path: &Path) -> IOResult<void> {
    @intrinsic("fs_create_dir_all")
}

function remove_file(path: &Path) -> IOResult<void> {
    @intrinsic("fs_remove_file")
}

function remove_dir(path: &Path) -> IOResult<void> {
    @intrinsic("fs_remove_dir")
}

function remove_dir_all(path: &Path) -> IOResult<void> {
    @intrinsic("fs_remove_dir_all")
}

function copy(from: &Path, to: &Path) -> IOResult<void> {
    @intrinsic("fs_copy")
}

function rename(from: &Path, to: &Path) -> IOResult<void> {
    @intrinsic("fs_rename")
}

function read_dir(path: &Path) -> IOResult<Vec<Path>> {
    @intrinsic("fs_read_dir")
}

export *
